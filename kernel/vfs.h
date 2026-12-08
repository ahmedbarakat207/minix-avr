#ifndef AVR_VFS_H
#define AVR_VFS_H

#include "flashfs.h"

#define AVR_VFS_ROOT 0
#define AVR_VFS_DIRECTORY 1
#define AVR_VFS_FILE 2
#define AVR_VFS_APPLET 3
#define AVR_VFS_PATH_SIZE 24
#define AVR_VFS_READ_ONLY -12

int avr_vfs_lookup(unsigned char cwd, const char *path);
unsigned char avr_vfs_type(unsigned char node);
unsigned int avr_vfs_size(unsigned char node);
int avr_vfs_readdir(unsigned char directory, unsigned char *cursor);
int avr_vfs_name(unsigned char node, char *name, unsigned char capacity);
unsigned int avr_vfs_read(unsigned char node, unsigned int offset,
			  char *buffer, unsigned char count);
int avr_vfs_path(unsigned char node, char *path, unsigned char capacity);
int avr_vfs_mount(void);
int avr_vfs_storage_ready(void);
int avr_vfs_format(void);
unsigned char avr_vfs_used_slots(void);
unsigned char avr_vfs_free_slots(void);
int avr_vfs_create_file(unsigned char cwd, const char *path,
			const char *data, unsigned char size);
int avr_vfs_replace_file(unsigned char cwd, const char *path,
			 const char *data, unsigned char size);
int avr_vfs_touch(unsigned char cwd, const char *path);
int avr_vfs_mkdir(unsigned char cwd, const char *path);
int avr_vfs_unlink(unsigned char cwd, const char *path);
int avr_vfs_rmdir(unsigned char cwd, const char *path);
int avr_vfs_rename(unsigned char cwd, const char *source,
		   const char *destination);
int avr_busybox_run(int argc, char **argv, unsigned char cwd);
int avr_busybox_vi_active(void);
void avr_busybox_vi_char(char ch);

#endif
