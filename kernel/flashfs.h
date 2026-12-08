#ifndef AVR_FLASHFS_H
#define AVR_FLASHFS_H

#define AVR_FLASHFS_BASE 0x5000U
#define AVR_FLASHFS_BOOT_BASE 0x7C00U
#define AVR_FLASHFS_PAGE_SIZE 128
#define AVR_FLASHFS_SLOT_COUNT 87
#define AVR_FLASHFS_NAME_SIZE 12
#define AVR_FLASHFS_FILE_SIZE 112
#define AVR_FLASHFS_ROOT_PARENT 0xFF

#define AVR_FS_TYPE_FILE 1
#define AVR_FS_TYPE_DIRECTORY 2

#define AVR_FS_OK 0
#define AVR_FS_UNFORMATTED -1
#define AVR_FS_NOT_FOUND -2
#define AVR_FS_EXISTS -3
#define AVR_FS_NO_SPACE -4
#define AVR_FS_TOO_LARGE -5
#define AVR_FS_BAD_NAME -6
#define AVR_FS_IO -7
#define AVR_FS_IS_DIRECTORY -8
#define AVR_FS_NOT_DIRECTORY -9
#define AVR_FS_NOT_EMPTY -10
#define AVR_FS_BAD_PATH -11

extern char avr_flashfs_data_buffer[AVR_FLASHFS_FILE_SIZE];

int avr_flashfs_mount(void);
int avr_flashfs_format(void);
int avr_flashfs_ready(void);
int avr_flashfs_find(unsigned char parent, const char *name);
int avr_flashfs_type(unsigned char slot);
unsigned char avr_flashfs_parent(unsigned char slot);
int avr_flashfs_name(unsigned char slot, char *name, unsigned char capacity);
unsigned char avr_flashfs_size(unsigned char slot);
unsigned int avr_flashfs_read(unsigned char slot, unsigned int offset,
			      char *buffer, unsigned char count);
int avr_flashfs_create_file(unsigned char parent, const char *name,
			    const char *data, unsigned char size);
int avr_flashfs_create_directory(unsigned char parent, const char *name);
int avr_flashfs_replace_file(unsigned char parent, const char *name,
			     const char *data, unsigned char size);
int avr_flashfs_delete(unsigned char slot);
int avr_flashfs_rename(unsigned char slot, unsigned char parent,
		       const char *name);
unsigned char avr_flashfs_used_slots(void);

#endif
