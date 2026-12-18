#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fbink.h>

typedef int (*fbink_open_fn)(void);
typedef int (*fbink_close_fn)(int);
typedef int (*fbink_init_fn)(int, const FBInkConfig*);
typedef int (*fbink_print_fn)(int, const char*, const FBInkConfig*);
typedef int (*fbink_wait_fn)(int, uint32_t);

int main(int argc, char** argv)
{
	if (argc != 3) {
		fprintf(stderr, "Usage: %s LIBRARY TEXT\n", argv[0]);
		return 2;
	}

	void* handle = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (handle == NULL) {
		return 1;
	}

	fbink_open_fn open_fn = (fbink_open_fn)dlsym(handle, "fbink_open");
	fbink_close_fn close_fn = (fbink_close_fn)dlsym(handle, "fbink_close");
	fbink_init_fn init_fn = (fbink_init_fn)dlsym(handle, "fbink_init");
	fbink_print_fn print_fn = (fbink_print_fn)dlsym(handle, "fbink_print");
	fbink_wait_fn wait_fn = (fbink_wait_fn)dlsym(handle, "fbink_wait_for_complete");

	if (open_fn == NULL || close_fn == NULL || init_fn == NULL ||
	    print_fn == NULL || wait_fn == NULL) {
		dlclose(handle);
		return 1;
	}

	int fbfd = open_fn();
	if (fbfd < 0) {
		dlclose(handle);
		return 1;
	}

	FBInkConfig config;
	memset(&config, 0, sizeof(config));
	config.row = -2;
	config.is_centered = true;
	config.voffset = -2;
	config.is_quiet = true;

	int result = init_fn(fbfd, &config);
	if (result >= 0) {
		result = print_fn(fbfd, argv[2], &config);
		wait_fn(fbfd, 0);
	}

	close_fn(fbfd);
	dlclose(handle);
	return result < 0 ? 1 : 0;
}
