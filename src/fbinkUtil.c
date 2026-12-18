#include <dlfcn.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#include <fbink.h>

typedef int (*fbink_open_fn)(void);
typedef int (*fbink_close_fn)(int);
typedef int (*fbink_init_fn)(int, const FBInkConfig*);
typedef int (*fbink_print_fn)(int, const char*, const FBInkConfig*);
typedef int (*fbink_print_image_fn)(int, const char*, short int, short int, const FBInkConfig*);
typedef int (*fbink_dump_fn)(int, FBInkDump*);
typedef int (*fbink_restore_fn)(int, const FBInkConfig*, const FBInkDump*);
typedef int (*fbink_free_dump_fn)(FBInkDump*);
typedef int (*fbink_wait_fn)(int, uint32_t);
typedef void (*fbink_get_state_fn)(const FBInkConfig*, FBInkState*);

static void write_u32(FILE* file, uint32_t value)
{
	unsigned char bytes[4] = {
		(unsigned char)(value & 0xff),
		(unsigned char)((value >> 8) & 0xff),
		(unsigned char)((value >> 16) & 0xff),
		(unsigned char)((value >> 24) & 0xff),
	};
	fwrite(bytes, 1, sizeof(bytes), file);
}

static void write_u64(FILE* file, uint64_t value)
{
	unsigned int i;
	for (i = 0; i < 8; i++) {
		fputc((int)((value >> (i * 8)) & 0xff), file);
	}
}

static int read_u32(FILE* file, uint32_t* value)
{
	unsigned char bytes[4];
	if (fread(bytes, 1, sizeof(bytes), file) != sizeof(bytes)) {
		return -1;
	}
	*value = (uint32_t)bytes[0] |
	         ((uint32_t)bytes[1] << 8) |
	         ((uint32_t)bytes[2] << 16) |
	         ((uint32_t)bytes[3] << 24);
	return 0;
}

static int read_u64(FILE* file, uint64_t* value)
{
	uint64_t result = 0;
	unsigned int i;
	for (i = 0; i < 8; i++) {
		int byte = fgetc(file);
		if (byte == EOF) {
			return -1;
		}
		result |= ((uint64_t)(unsigned char)byte) << (i * 8);
	}
	*value = result;
	return 0;
}

static int write_snapshot(const char* path, FBInkDump* dump)
{
	char temp_path[4096];
	FILE* file;
	int result = 0;

	if (strlen(path) + 5 >= sizeof(temp_path)) {
		return -1;
	}
	snprintf(temp_path, sizeof(temp_path), "%s.tmp", path);

	file = fopen(temp_path, "wb");
	if (file == NULL) {
		return -1;
	}

	write_u32(file, 0x31424648);
	write_u32(file, 1);
	write_u64(file, dump->stride);
	write_u64(file, dump->size);
	write_u32(file, dump->area.left);
	write_u32(file, dump->area.top);
	write_u32(file, dump->area.width);
	write_u32(file, dump->area.height);
	write_u32(file, dump->clip.left);
	write_u32(file, dump->clip.top);
	write_u32(file, dump->clip.width);
	write_u32(file, dump->clip.height);
	write_u32(file, dump->rota);
	write_u32(file, dump->bpp);
	write_u32(file, dump->is_full ? 1 : 0);

	if (dump->size > 0 && fwrite(dump->data, 1, dump->size, file) != dump->size) {
		result = -1;
	}
	if (result == 0 && fflush(file) != 0) {
		result = -1;
	}
	fclose(file);

	if (result == 0 && rename(temp_path, path) != 0) {
		result = -1;
	}
	if (result != 0) {
		unlink(temp_path);
	}
	return result;
}

static int read_snapshot(const char* path, FBInkDump* dump)
{
	FILE* file;
	uint32_t magic, version, value;
	uint64_t stride, size;

	memset(dump, 0, sizeof(*dump));
	file = fopen(path, "rb");
	if (file == NULL) {
		return -1;
	}

	if (read_u32(file, &magic) != 0 || magic != 0x31424648 ||
	    read_u32(file, &version) != 0 || version != 1 ||
	    read_u64(file, &stride) != 0 ||
	    read_u64(file, &size) != 0 ||
	    read_u32(file, &value) != 0) {
		fclose(file);
		return -1;
	}
	dump->area.left = (unsigned short int)value;
	if (read_u32(file, &value) != 0) { fclose(file); return -1; }
	dump->area.top = (unsigned short int)value;
	if (read_u32(file, &value) != 0) { fclose(file); return -1; }
	dump->area.width = (unsigned short int)value;
	if (read_u32(file, &value) != 0) { fclose(file); return -1; }
	dump->area.height = (unsigned short int)value;
	if (read_u32(file, &value) != 0) { fclose(file); return -1; }
	dump->clip.left = (unsigned short int)value;
	if (read_u32(file, &value) != 0) { fclose(file); return -1; }
	dump->clip.top = (unsigned short int)value;
	if (read_u32(file, &value) != 0) { fclose(file); return -1; }
	dump->clip.width = (unsigned short int)value;
	if (read_u32(file, &value) != 0) { fclose(file); return -1; }
	dump->clip.height = (unsigned short int)value;
	if (read_u32(file, &value) != 0) { fclose(file); return -1; }
	dump->rota = (uint8_t)value;
	if (read_u32(file, &value) != 0) { fclose(file); return -1; }
	dump->bpp = (uint8_t)value;
	if (read_u32(file, &value) != 0) { fclose(file); return -1; }
	dump->is_full = value != 0;
	dump->stride = (size_t)stride;
	dump->size = (size_t)size;

	if (size == 0 || size > 256 * 1024 * 1024) {
		fclose(file);
		return -1;
	}
	dump->data = malloc(dump->size);
	if (dump->data == NULL) {
		fclose(file);
		return -1;
	}
	if (fread(dump->data, 1, dump->size, file) != dump->size) {
		free(dump->data);
		memset(dump, 0, sizeof(*dump));
		fclose(file);
		return -1;
	}
	fclose(file);
	return 0;
}

static const char* centered_variant(const char* path, uint32_t width, uint32_t height)
{
	static char variant[4096];
	char copy[4096];
	char* slash;
	char* dot;

	if (width == 0 || height == 0 || strlen(path) >= sizeof(copy)) {
		return path;
	}
	snprintf(copy, sizeof(copy), "%s", path);
	slash = strrchr(copy, '/');
	dot = strrchr(slash != NULL ? slash : copy, '.');
	if (dot == NULL) {
		return path;
	}
	*dot = '\0';

	if (snprintf(variant, sizeof(variant), "%s-%ux%u.png",
	             copy, width, height) >= (int)sizeof(variant)) {
		return path;
	}

	struct stat info;
	if (stat(variant, &info) == 0 && S_ISREG(info.st_mode)) {
		return variant;
	}
	return path;
}

int main(int argc, char** argv)
{
	void* handle;
	fbink_open_fn open_fn;
	fbink_close_fn close_fn;
	fbink_init_fn init_fn;
	fbink_print_fn print_fn;
	fbink_print_image_fn print_image_fn;
	fbink_dump_fn dump_fn;
	fbink_restore_fn restore_fn;
	fbink_free_dump_fn free_dump_fn;
	fbink_wait_fn wait_fn;
	fbink_get_state_fn get_state_fn;
	int fbfd;
	FBInkConfig config;
	int result = 1;

	if (argc < 4) {
		fprintf(stderr,
		        "Usage: %s LIBRARY snapshot FILE | image FILE [--center] | text TEXT | restore FILE\n",
		        argv[0]);
		return 2;
	}

	handle = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (handle == NULL) {
		fprintf(stderr, "Failed to load FBInk: %s\n", dlerror());
		return 1;
	}

	open_fn = (fbink_open_fn)dlsym(handle, "fbink_open");
	close_fn = (fbink_close_fn)dlsym(handle, "fbink_close");
	init_fn = (fbink_init_fn)dlsym(handle, "fbink_init");
	print_fn = (fbink_print_fn)dlsym(handle, "fbink_print");
	print_image_fn = (fbink_print_image_fn)dlsym(handle, "fbink_print_image");
	dump_fn = (fbink_dump_fn)dlsym(handle, "fbink_dump");
	restore_fn = (fbink_restore_fn)dlsym(handle, "fbink_restore");
	free_dump_fn = (fbink_free_dump_fn)dlsym(handle, "fbink_free_dump_data");
	wait_fn = (fbink_wait_fn)dlsym(handle, "fbink_wait_for_complete");
	get_state_fn = (fbink_get_state_fn)dlsym(handle, "fbink_get_state");

	if (open_fn == NULL || close_fn == NULL || init_fn == NULL ||
	    wait_fn == NULL ||
	    ((strcmp(argv[2], "snapshot") == 0 && (dump_fn == NULL || free_dump_fn == NULL)) ||
	     (strcmp(argv[2], "restore") == 0 && restore_fn == NULL) ||
	     (strcmp(argv[2], "image") == 0 && (print_image_fn == NULL || get_state_fn == NULL)) ||
	     (strcmp(argv[2], "text") == 0 && print_fn == NULL))) {
		dlclose(handle);
		return 1;
	}

	if (strcmp(argv[2], "image") == 0) {
		FBInkConfig image_config;
		const char* image_path = argv[3];
		memset(&image_config, 0, sizeof(image_config));
		image_config.is_quiet = true;

		int center = argc >= 5 && strcmp(argv[4], "--center") == 0;
		if (center) {
			FBInkState state;
			memset(&state, 0, sizeof(state));
			image_config.halign = CENTER;
			image_config.valign = CENTER;
			if (init_fn(FBFD_AUTO, &image_config) < 0) {
				dlclose(handle);
				return 1;
			}
			get_state_fn(&image_config, &state);
			image_path = centered_variant(image_path, state.view_width, state.view_height);
		} else if (init_fn(FBFD_AUTO, &image_config) < 0) {
			dlclose(handle);
			return 1;
		}

		result = print_image_fn(FBFD_AUTO, image_path, 0, 0, &image_config) == 0 ? 0 : 1;
		wait_fn(FBFD_AUTO, 0);
		close_fn(FBFD_AUTO);
		dlclose(handle);
		return result;
	}

	fbfd = open_fn();
	if (fbfd < 0) {
		dlclose(handle);
		return 1;
	}

	memset(&config, 0, sizeof(config));
	config.is_quiet = true;
	config.halign = CENTER;
	config.valign = CENTER;

	if (init_fn(fbfd, &config) < 0) {
		close_fn(fbfd);
		dlclose(handle);
		return 1;
	}

	if (strcmp(argv[2], "snapshot") == 0) {
		FBInkDump dump;
		memset(&dump, 0, sizeof(dump));
		if (dump_fn(fbfd, &dump) == 0) {
			result = write_snapshot(argv[3], &dump) == 0 ? 0 : 1;
			free_dump_fn(&dump);
		}
	} else if (strcmp(argv[2], "restore") == 0) {
		FBInkDump dump;
		if (read_snapshot(argv[3], &dump) == 0) {
			result = restore_fn(fbfd, &config, &dump) == 0 ? 0 : 1;
			if (wait_fn != NULL) {
				wait_fn(fbfd, 0);
			}
			free(dump.data);
		}
	} else if (strcmp(argv[2], "text") == 0) {
		config.row = -2;
		result = print_fn(fbfd, argv[3], &config) < 0 ? 1 : 0;
		wait_fn(fbfd, 0);
	} else {
		result = 2;
	}

	close_fn(fbfd);
	dlclose(handle);
	return result;
}
