/* The program keeps its settings in /data/jf-* and its assets in /app0, as on the console. An Android app has neither, so
 * the linker (--wrap) sends every file call through here, where those two become folders of the app's own.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <dirent.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

const char *android_path(const char *path, char *out, unsigned long size);
#define P(path) char buf[1024]; const char *real = android_path(path, buf, sizeof(buf))

FILE *__real_fopen(const char *, const char *);
FILE *__wrap_fopen(const char *path, const char *mode) { P(path); return __real_fopen(real, mode); }
int __real_open(const char *, int, ...);
int __wrap_open(const char *path, int flags, ...)
{
	mode_t mode = 0;
	if (flags & (O_CREAT | O_TMPFILE)) {
		va_list args;
		va_start(args, flags);
		mode = (mode_t)va_arg(args, int);
		va_end(args);
	}
	P(path);
	return __real_open(real, flags, mode);
}
int __real_stat(const char *, struct stat *);
int __wrap_stat(const char *path, struct stat *st) { P(path); return __real_stat(real, st); }
int __real_access(const char *, int);
int __wrap_access(const char *path, int mode) { P(path); return __real_access(real, mode); }
int __real_mkdir(const char *, mode_t);
int __wrap_mkdir(const char *path, mode_t mode) { P(path); return __real_mkdir(real, mode); }
int __real_chmod(const char *, mode_t);
int __wrap_chmod(const char *path, mode_t mode) { P(path); return __real_chmod(real, mode); }
int __real_remove(const char *);
int __wrap_remove(const char *path) { P(path); return __real_remove(real); }
int __real_unlink(const char *);
int __wrap_unlink(const char *path) { P(path); return __real_unlink(real); }
int __real_rename(const char *, const char *);
int __wrap_rename(const char *from, const char *to)
{
	char other[1024];
	P(from);
	return __real_rename(real, android_path(to, other, sizeof(other)));
}
DIR *__real_opendir(const char *);
DIR *__wrap_opendir(const char *path) { P(path); return __real_opendir(real); }
