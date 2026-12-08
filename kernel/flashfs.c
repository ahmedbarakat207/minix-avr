#include "flashfs.h"

#include <avr/io.h>
#include <avr/pgmspace.h>
#include <stdint.h>

#ifndef AVR_QEMU_NO_SPM
#include <avr/boot.h>
#include <avr/interrupt.h>
#endif

#define FLASHFS_SLOT_STATE 0
#define FLASHFS_SLOT_TYPE 1
#define FLASHFS_SLOT_PARENT 2
#define FLASHFS_SLOT_NAME 3
#define FLASHFS_SLOT_LENGTH 15
#define FLASHFS_SLOT_DATA 16
#define FLASHFS_STATE_VALID 0xA5
#define FLASHFS_STATE_DELETED 0x00
#define FLASHFS_HEADER_VERSION 1

typedef char flashfs_page_size[(SPM_PAGESIZE ==
	AVR_FLASHFS_PAGE_SIZE) ? 1 : -1];
typedef char flashfs_partition_size[
	(AVR_FLASHFS_BASE + (AVR_FLASHFS_SLOT_COUNT + 1U) *
	 AVR_FLASHFS_PAGE_SIZE == AVR_FLASHFS_BOOT_BASE) ? 1 : -1];

char avr_flashfs_data_buffer[AVR_FLASHFS_FILE_SIZE];

static unsigned char flashfs_mounted;

static unsigned char read_flash(address)
unsigned int address;
{
  return(pgm_read_byte((const void *)(uintptr_t)address));
}

static unsigned int slot_address(slot)
unsigned char slot;
{
  return(AVR_FLASHFS_BASE +
	 (unsigned int)(slot + 1) * AVR_FLASHFS_PAGE_SIZE);
}

static int valid_name(name, length)
const char *name;
unsigned char *length;
{
  unsigned char i;

  if (name == 0 || name[0] == '\0') return(0);
  for (i = 0; name[i] != '\0'; i++) {
	if (i >= AVR_FLASHFS_NAME_SIZE - 1 || name[i] == '/') return(0);
  }
  if ((i == 1 && name[0] == '.') ||
      (i == 2 && name[0] == '.' && name[1] == '.')) return(0);
  *length = i;
  return(1);
}

static int slot_valid(slot)
unsigned char slot;
{
  unsigned int base, parent_base;
  unsigned char i, length, type, parent, c;

  if (!flashfs_mounted || slot >= AVR_FLASHFS_SLOT_COUNT) return(0);
  base = slot_address(slot);
  if (read_flash(base + FLASHFS_SLOT_STATE) != FLASHFS_STATE_VALID)
	return(0);
  type = read_flash(base + FLASHFS_SLOT_TYPE);
  if (type != AVR_FS_TYPE_FILE && type != AVR_FS_TYPE_DIRECTORY)
	return(0);
  parent = read_flash(base + FLASHFS_SLOT_PARENT);
  if (parent != AVR_FLASHFS_ROOT_PARENT) {
	if (parent >= AVR_FLASHFS_SLOT_COUNT || parent == slot) return(0);
	parent_base = slot_address(parent);
	if (read_flash(parent_base + FLASHFS_SLOT_STATE) !=
	    FLASHFS_STATE_VALID ||
	    read_flash(parent_base + FLASHFS_SLOT_TYPE) !=
	    AVR_FS_TYPE_DIRECTORY) return(0);
  }
  length = read_flash(base + FLASHFS_SLOT_LENGTH);
  if (length > AVR_FLASHFS_FILE_SIZE ||
      (type == AVR_FS_TYPE_DIRECTORY && length != 0)) return(0);
  for (i = 0; i < AVR_FLASHFS_NAME_SIZE; i++) {
	c = read_flash(base + FLASHFS_SLOT_NAME + i);
	if (c == '\0') return(i != 0);
	if (i == AVR_FLASHFS_NAME_SIZE - 1 || c == '/') return(0);
  }
  return(0);
}

static int parent_valid(parent)
unsigned char parent;
{
  return(parent == AVR_FLASHFS_ROOT_PARENT ||
	 (parent < AVR_FLASHFS_SLOT_COUNT &&
	  slot_valid(parent) &&
	  read_flash(slot_address(parent) + FLASHFS_SLOT_TYPE) ==
		  AVR_FS_TYPE_DIRECTORY));
}

static int name_matches(slot, name, length)
unsigned char slot;
const char *name;
unsigned char length;
{
  unsigned int address;
  unsigned char i;

  address = slot_address(slot) + FLASHFS_SLOT_NAME;
  for (i = 0; i < length; i++)
	if (read_flash(address + i) != (unsigned char)name[i]) return(0);
  return(read_flash(address + length) == '\0');
}

static int write_slot(slot, state, type, parent, name, name_length,
		      data, size)
unsigned char slot;
unsigned char state;
unsigned char type;
unsigned char parent;
const char *name;
unsigned char name_length;
const char *data;
unsigned char size;
{
  extern unsigned char avr_boot_flash_write_record_page(unsigned int,
		unsigned char, unsigned char, unsigned char, const char *,
		unsigned char, const char *, unsigned char);

  return(avr_boot_flash_write_record_page(slot_address(slot), state, type,
					  parent, name, name_length,
					  data, size) ? AVR_FS_OK :
					  AVR_FS_IO);
}

int avr_flashfs_mount()
{
  unsigned int base;

  base = AVR_FLASHFS_BASE;
  flashfs_mounted =
	(read_flash(base) == 'M' &&
	 read_flash(base + 1) == '1' &&
	 read_flash(base + 2) == 'F' &&
	 read_flash(base + 3) == 'S' &&
	 read_flash(base + 4) == FLASHFS_HEADER_VERSION &&
	 read_flash(base + 5) == AVR_FLASHFS_SLOT_COUNT &&
	 read_flash(base + 6) == AVR_FLASHFS_PAGE_SIZE &&
	 read_flash(base + 7) == 0);
  return(flashfs_mounted);
}

int avr_flashfs_format()
{
  unsigned char slot;
  extern unsigned char avr_boot_flash_erase_page(unsigned int);
  extern unsigned char avr_boot_flash_write_header(unsigned int);

  flashfs_mounted = 0;
  if (!avr_boot_flash_erase_page(AVR_FLASHFS_BASE)) return(AVR_FS_IO);
  for (slot = 0; slot < AVR_FLASHFS_SLOT_COUNT; slot++)
	if (!avr_boot_flash_erase_page(slot_address(slot)))
		return(AVR_FS_IO);
  if (!avr_boot_flash_write_header(AVR_FLASHFS_BASE))
	return(AVR_FS_IO);
  if (!avr_flashfs_mount()) return(AVR_FS_IO);
  return(AVR_FS_OK);
}

int avr_flashfs_ready()
{
  return(flashfs_mounted);
}

int avr_flashfs_find(parent, name)
unsigned char parent;
const char *name;
{
  unsigned char slot, length;
  unsigned int base;

  if (!flashfs_mounted || !parent_valid(parent) ||
      !valid_name(name, &length)) return(AVR_FS_NOT_FOUND);
  for (slot = 0; slot < AVR_FLASHFS_SLOT_COUNT; slot++) {
	if (!slot_valid(slot)) continue;
	base = slot_address(slot);
	if (read_flash(base + FLASHFS_SLOT_PARENT) == parent &&
	    name_matches(slot, name, length)) return(slot);
  }
  return(AVR_FS_NOT_FOUND);
}

int avr_flashfs_type(slot)
unsigned char slot;
{
  if (!slot_valid(slot)) return(0);
  return(read_flash(slot_address(slot) + FLASHFS_SLOT_TYPE));
}

unsigned char avr_flashfs_parent(slot)
unsigned char slot;
{
  if (!slot_valid(slot)) return(AVR_FLASHFS_ROOT_PARENT);
  return(read_flash(slot_address(slot) + FLASHFS_SLOT_PARENT));
}

int avr_flashfs_name(slot, name, capacity)
unsigned char slot;
char *name;
unsigned char capacity;
{
  unsigned int base;
  unsigned char i, c;

  if (!slot_valid(slot) || name == 0 || capacity == 0) return(-1);
  base = slot_address(slot) + FLASHFS_SLOT_NAME;
  for (i = 0; i < capacity && i < AVR_FLASHFS_NAME_SIZE; i++) {
	c = read_flash(base + i);
	name[i] = c;
	if (c == '\0') return(0);
  }
  name[capacity - 1] = '\0';
  return(-1);
}

unsigned char avr_flashfs_size(slot)
unsigned char slot;
{
  if (!slot_valid(slot) ||
      read_flash(slot_address(slot) + FLASHFS_SLOT_TYPE) != AVR_FS_TYPE_FILE)
	return(0);
  return(read_flash(slot_address(slot) + FLASHFS_SLOT_LENGTH));
}

unsigned int avr_flashfs_read(slot, offset, buffer, count)
unsigned char slot;
unsigned int offset;
char *buffer;
unsigned char count;
{
  unsigned int base, size, i;

  if (!slot_valid(slot) || buffer == 0 ||
      read_flash(slot_address(slot) + FLASHFS_SLOT_TYPE) != AVR_FS_TYPE_FILE)
	return(0);
  size = avr_flashfs_size(slot);
  if (offset >= size) return(0);
  if (count > size - offset) count = size - offset;
  base = slot_address(slot) + FLASHFS_SLOT_DATA + offset;
  for (i = 0; i < count; i++) buffer[i] = read_flash(base + i);
  return(count);
}

static int write_checked(slot, type, parent, name, name_length, data, size)
unsigned char slot;
unsigned char type;
unsigned char parent;
const char *name;
unsigned char name_length;
const char *data;
unsigned char size;
{
  unsigned char i;
  unsigned int base;

  if (write_slot(slot, FLASHFS_STATE_VALID, type, parent, name, name_length,
		 data, size) != AVR_FS_OK) return(AVR_FS_IO);
  if (!slot_valid(slot)) return(AVR_FS_IO);
  base = slot_address(slot);
  for (i = 0; i < size; i++)
	if (read_flash(base + FLASHFS_SLOT_DATA + i) !=
	    (unsigned char)data[i]) return(AVR_FS_IO);
  return(AVR_FS_OK);
}

static int create_record(parent, name, type, data, size)
unsigned char parent;
const char *name;
unsigned char type;
const char *data;
unsigned char size;
{
  unsigned char slot, name_length;
  int result;

  if (!flashfs_mounted) return(AVR_FS_UNFORMATTED);
  if (!parent_valid(parent)) return(AVR_FS_NOT_DIRECTORY);
  if (!valid_name(name, &name_length)) return(AVR_FS_BAD_NAME);
  if (type == AVR_FS_TYPE_FILE && size > AVR_FLASHFS_FILE_SIZE)
	return(AVR_FS_TOO_LARGE);
  if (type == AVR_FS_TYPE_DIRECTORY && size != 0)
	return(AVR_FS_BAD_NAME);
  if (size != 0 && data == 0) return(AVR_FS_BAD_NAME);
  if (avr_flashfs_find(parent, name) >= 0) return(AVR_FS_EXISTS);
  for (slot = 0; slot < AVR_FLASHFS_SLOT_COUNT; slot++)
	if (read_flash(slot_address(slot) + FLASHFS_SLOT_STATE) !=
	    FLASHFS_STATE_VALID) break;
  if (slot == AVR_FLASHFS_SLOT_COUNT) return(AVR_FS_NO_SPACE);
  result = write_checked(slot, type, parent, name, name_length, data, size);
  return(result);
}

int avr_flashfs_create_file(parent, name, data, size)
unsigned char parent;
const char *name;
const char *data;
unsigned char size;
{
  return(create_record(parent, name, AVR_FS_TYPE_FILE, data, size));
}

int avr_flashfs_create_directory(parent, name)
unsigned char parent;
const char *name;
{
  return(create_record(parent, name, AVR_FS_TYPE_DIRECTORY, 0, 0));
}

int avr_flashfs_replace_file(parent, name, data, size)
unsigned char parent;
const char *name;
const char *data;
unsigned char size;
{
  unsigned char name_length, slot;
  int found;
  int result;

  if (!flashfs_mounted) return(AVR_FS_UNFORMATTED);
  if (!valid_name(name, &name_length)) return(AVR_FS_BAD_NAME);
  if (size > AVR_FLASHFS_FILE_SIZE) return(AVR_FS_TOO_LARGE);
  if (size != 0 && data == 0) return(AVR_FS_BAD_NAME);
  found = avr_flashfs_find(parent, name);
  if (found < 0) return(AVR_FS_NOT_FOUND);
  slot = found;
  if (avr_flashfs_type(slot) != AVR_FS_TYPE_FILE)
	return(AVR_FS_IS_DIRECTORY);
  result = write_checked(slot, AVR_FS_TYPE_FILE, parent, name, name_length,
			 data, size);
  return(result);
}

int avr_flashfs_delete(slot)
unsigned char slot;
{
  unsigned char child;
  unsigned int base;

  if (!slot_valid(slot)) return(AVR_FS_NOT_FOUND);
  if (avr_flashfs_type(slot) == AVR_FS_TYPE_DIRECTORY) {
	for (child = 0; child < AVR_FLASHFS_SLOT_COUNT; child++)
		if (slot_valid(child) &&
		    avr_flashfs_parent(child) == slot) return(AVR_FS_NOT_EMPTY);
  }
  if (write_slot(slot, FLASHFS_STATE_DELETED, 0xFF, 0xFF, 0, 0, 0, 0) !=
      AVR_FS_OK) return(AVR_FS_IO);
  base = slot_address(slot);
  if (read_flash(base + FLASHFS_SLOT_STATE) != FLASHFS_STATE_DELETED)
	return(AVR_FS_IO);
  return(AVR_FS_OK);
}

int avr_flashfs_rename(slot, parent, name)
unsigned char slot;
unsigned char parent;
const char *name;
{
  unsigned char type, size, name_length, ancestor, i;
  int existing, result;

  if (!slot_valid(slot)) return(AVR_FS_NOT_FOUND);
  if (!parent_valid(parent)) return(AVR_FS_NOT_DIRECTORY);
  if (!valid_name(name, &name_length)) return(AVR_FS_BAD_NAME);
  existing = avr_flashfs_find(parent, name);
  if (existing >= 0 && existing != slot) return(AVR_FS_EXISTS);

  type = avr_flashfs_type(slot);
  if (type == AVR_FS_TYPE_DIRECTORY && parent != AVR_FLASHFS_ROOT_PARENT) {
	ancestor = parent;
	for (i = 0; i < AVR_FLASHFS_SLOT_COUNT; i++) {
		if (ancestor == slot) return(AVR_FS_BAD_PATH);
		ancestor = avr_flashfs_parent(ancestor);
		if (ancestor == AVR_FLASHFS_ROOT_PARENT) break;
		if (ancestor >= AVR_FLASHFS_SLOT_COUNT)
			return(AVR_FS_BAD_PATH);
	}
	if (i == AVR_FLASHFS_SLOT_COUNT) return(AVR_FS_BAD_PATH);
  }
  size = avr_flashfs_size(slot);
  if (type == AVR_FS_TYPE_FILE &&
      avr_flashfs_read(slot, 0, avr_flashfs_data_buffer, size) != size)
	return(AVR_FS_IO);
  result = write_checked(slot, type, parent, name, name_length,
			 type == AVR_FS_TYPE_FILE ?
			 avr_flashfs_data_buffer : 0, size);
  return(result);
}

unsigned char avr_flashfs_used_slots()
{
  unsigned char slot, used;

  used = 0;
  for (slot = 0; slot < AVR_FLASHFS_SLOT_COUNT; slot++)
	if (slot_valid(slot)) used++;
  return(used);
}

#ifdef AVR_QEMU_NO_SPM
unsigned char avr_boot_flash_erase_page(unsigned int address)
{
  (void)address;
  return(0);
}

unsigned char avr_boot_flash_write_header(unsigned int address)
{
  (void)address;
  return(0);
}

unsigned char avr_boot_flash_write_record_page(unsigned int address,
		unsigned char state, unsigned char type, unsigned char parent,
		const char *name, unsigned char name_length, const char *data,
		unsigned char size)
{
  (void)address;
  (void)state;
  (void)type;
  (void)parent;
  (void)name;
  (void)name_length;
  (void)data;
  (void)size;
  return(0);
}
#else
static unsigned char __attribute__((section(".bootloader"), noinline, used))
boot_wait_spm(void);

static unsigned char __attribute__((section(".bootloader"), noinline, used))
boot_wait_spm(void)
{
  volatile unsigned int timeout;

  timeout = 0xFFFF;
  while (boot_spm_busy() && timeout != 0) timeout--;
  return(!boot_spm_busy());
}

unsigned char __attribute__((section(".bootloader"), noinline, used))
avr_boot_flash_erase_page(unsigned int address)
{
  unsigned char sreg;

  sreg = SREG;
  cli();
  boot_page_erase(address);
  if (!boot_wait_spm()) {
	boot_rww_enable();
	SREG = sreg;
	return(0);
  }
  boot_rww_enable();
  SREG = sreg;
  return(1);
}

unsigned char __attribute__((section(".bootloader"), noinline, used))
avr_boot_flash_write_header(unsigned int address)
{
  unsigned char sreg, i, low, high, value;
  unsigned int offset, position, word;

  sreg = SREG;
  cli();
  boot_page_erase(address);
  if (!boot_wait_spm()) {
	boot_rww_enable();
	SREG = sreg;
	return(0);
  }
  for (offset = 0; offset < AVR_FLASHFS_PAGE_SIZE; offset += 2) {
	low = 0xFF;
	high = 0xFF;
	for (i = 0; i < 2; i++) {
		position = offset + i;
		value = 0xFF;
		if (position == 0) value = 'M';
		else if (position == 1) value = '1';
		else if (position == 2) value = 'F';
		else if (position == 3) value = 'S';
		else if (position == 4) value = FLASHFS_HEADER_VERSION;
		else if (position == 5) value = AVR_FLASHFS_SLOT_COUNT;
		else if (position == 6) value = AVR_FLASHFS_PAGE_SIZE;
		else if (position == 7) value = 0;
		if (i == 0) low = value;
		else high = value;
	}
	word = low | ((unsigned int)high << 8);
	boot_page_fill(address + offset, word);
  }
  boot_page_write(address);
  if (!boot_wait_spm()) {
	boot_rww_enable();
	SREG = sreg;
	return(0);
  }
  boot_rww_enable();
  SREG = sreg;
  return(1);
}

unsigned char __attribute__((section(".bootloader"), noinline, used))
avr_boot_flash_write_record_page(unsigned int address, unsigned char state,
		unsigned char type, unsigned char parent, const char *name,
		unsigned char name_length, const char *data, unsigned char size)
{
  unsigned char sreg, i, low, high, value;
  unsigned int offset, position, word, index;

  sreg = SREG;
  cli();
  boot_page_erase(address);
  if (!boot_wait_spm()) {
	boot_rww_enable();
	SREG = sreg;
	return(0);
  }
  for (offset = 0; offset < AVR_FLASHFS_PAGE_SIZE; offset += 2) {
	low = 0xFF;
	high = 0xFF;
	for (i = 0; i < 2; i++) {
		position = offset + i;
		value = 0xFF;
		if (position == FLASHFS_SLOT_STATE) value = state;
		else if (position == FLASHFS_SLOT_TYPE) value = type;
		else if (position == FLASHFS_SLOT_PARENT) value = parent;
		else if (position >= FLASHFS_SLOT_NAME &&
			 position < FLASHFS_SLOT_LENGTH) {
			index = position - FLASHFS_SLOT_NAME;
			if (name != 0 && index <= name_length)
				value = name[index];
			else
				value = '\0';
		} else if (position == FLASHFS_SLOT_LENGTH) {
			value = size;
		} else if (position >= FLASHFS_SLOT_DATA &&
			   position < (unsigned int)FLASHFS_SLOT_DATA + size &&
			   data != 0) {
			value = data[position - FLASHFS_SLOT_DATA];
		}
		if (i == 0) low = value;
		else high = value;
	}
	word = low | ((unsigned int)high << 8);
	boot_page_fill(address + offset, word);
  }
  boot_page_write(address);
  if (!boot_wait_spm()) {
	boot_rww_enable();
	SREG = sreg;
	return(0);
  }
  boot_rww_enable();
  SREG = sreg;
  return(1);
}
#endif
