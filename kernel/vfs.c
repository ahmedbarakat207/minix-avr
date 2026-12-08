#include "vfs.h"

#include <avr/pgmspace.h>

typedef struct {
  PGM_P name;
  PGM_P data;
  unsigned int size;
  unsigned char parent;
  unsigned char type;
} vfs_node;

static const char name_root[] PROGMEM = "";
static const char name_bin[] PROGMEM = "bin";
static const char name_etc[] PROGMEM = "etc";
static const char name_proc[] PROGMEM = "proc";
static const char name_busybox[] PROGMEM = "busybox";
static const char name_ls[] PROGMEM = "ls";
static const char name_cat[] PROGMEM = "cat";
static const char name_pwd[] PROGMEM = "pwd";
static const char name_echo[] PROGMEM = "echo";
static const char name_uname[] PROGMEM = "uname";
static const char name_tmp[] PROGMEM = "tmp";
static const char name_issue[] PROGMEM = "issue";
static const char name_motd[] PROGMEM = "motd";
static const char name_version[] PROGMEM = "version";
static const char name_meminfo[] PROGMEM = "meminfo";
static const char name_rm[] PROGMEM = "rm";
static const char name_mv[] PROGMEM = "mv";
static const char name_cp[] PROGMEM = "cp";
static const char name_touch[] PROGMEM = "touch";
static const char name_mkfs[] PROGMEM = "mkfs";
static const char name_df[] PROGMEM = "df";
static const char name_mkdir[] PROGMEM = "mkdir";
static const char name_rmdir[] PROGMEM = "rmdir";
static const char name_vi[] PROGMEM = "vi";

static const char data_issue[] PROGMEM =
	"MINIX 1 AVR\nFlash-backed VFS\n";
static const char data_motd[] PROGMEM =
	"System files are read-only; /tmp uses reserved writable flash.\n"
	"Run mkfs --yes to initialize the /tmp filesystem.\n";
static const char data_version[] PROGMEM =
	"MINIX 1 AVR shared-address-space kernel\n";
static const char data_meminfo[] PROGMEM =
	"SRAM: 2048 bytes\n"
	"Flash: 32768 bytes\n"
	"VFS: read-only system tree plus writable flash under /tmp\n";

static const vfs_node vfs_nodes[] PROGMEM = {
	{name_root, 0, 0, AVR_VFS_ROOT, AVR_VFS_DIRECTORY},
	{name_bin, 0, 0, AVR_VFS_ROOT, AVR_VFS_DIRECTORY},
	{name_etc, 0, 0, AVR_VFS_ROOT, AVR_VFS_DIRECTORY},
	{name_proc, 0, 0, AVR_VFS_ROOT, AVR_VFS_DIRECTORY},
	{name_busybox, 0, 0, 1, AVR_VFS_APPLET},
	{name_ls, 0, 0, 1, AVR_VFS_APPLET},
	{name_cat, 0, 0, 1, AVR_VFS_APPLET},
	{name_pwd, 0, 0, 1, AVR_VFS_APPLET},
	{name_echo, 0, 0, 1, AVR_VFS_APPLET},
	{name_issue, data_issue, sizeof(data_issue) - 1, 2, AVR_VFS_FILE},
	{name_motd, data_motd, sizeof(data_motd) - 1, 2, AVR_VFS_FILE},
	{name_version, data_version, sizeof(data_version) - 1, 3, AVR_VFS_FILE},
	{name_meminfo, data_meminfo, sizeof(data_meminfo) - 1, 3, AVR_VFS_FILE},
	{name_uname, 0, 0, 1, AVR_VFS_APPLET},
	{name_tmp, 0, 0, AVR_VFS_ROOT, AVR_VFS_DIRECTORY},
	{name_rm, 0, 0, 1, AVR_VFS_APPLET},
	{name_mv, 0, 0, 1, AVR_VFS_APPLET},
	{name_cp, 0, 0, 1, AVR_VFS_APPLET},
	{name_touch, 0, 0, 1, AVR_VFS_APPLET},
	{name_mkfs, 0, 0, 1, AVR_VFS_APPLET},
	{name_df, 0, 0, 1, AVR_VFS_APPLET},
	{name_mkdir, 0, 0, 1, AVR_VFS_APPLET},
	{name_rmdir, 0, 0, 1, AVR_VFS_APPLET},
	{name_vi, 0, 0, 1, AVR_VFS_APPLET}
};

#define VFS_NODE_COUNT (sizeof(vfs_nodes) / sizeof(vfs_nodes[0]))
#define VFS_TMP_NODE 14
#define VFS_DYNAMIC_BASE ((int)VFS_NODE_COUNT)

static char vfs_component[12];
static unsigned char vfs_path_chain[16];
static char vfs_path_name[12];
static char vfs_parent_path[AVR_VFS_PATH_SIZE];
static char vfs_target_name[AVR_FLASHFS_NAME_SIZE];
static unsigned char vfs_target_parent;

static PGM_P node_name(unsigned char node)
{
  return((PGM_P)pgm_read_ptr(&vfs_nodes[node].name));
}

static unsigned char node_parent(unsigned char node)
{
  unsigned char parent;

  if (node >= VFS_DYNAMIC_BASE &&
      node < VFS_DYNAMIC_BASE + AVR_FLASHFS_SLOT_COUNT) {
	parent = avr_flashfs_parent(node - VFS_DYNAMIC_BASE);
	return(parent == AVR_FLASHFS_ROOT_PARENT ? VFS_TMP_NODE :
	       VFS_DYNAMIC_BASE + parent);
  }
  return(pgm_read_byte(&vfs_nodes[node].parent));
}

unsigned char avr_vfs_type(node)
unsigned char node;
{
  if (node >= VFS_DYNAMIC_BASE &&
      node < VFS_DYNAMIC_BASE + AVR_FLASHFS_SLOT_COUNT) {
	unsigned char type = avr_flashfs_type(node - VFS_DYNAMIC_BASE);
	if (type == AVR_FS_TYPE_FILE) return(AVR_VFS_FILE);
	if (type == AVR_FS_TYPE_DIRECTORY) return(AVR_VFS_DIRECTORY);
	return(0);
  }
  if (node >= VFS_NODE_COUNT) return(0);
  return(pgm_read_byte(&vfs_nodes[node].type));
}

unsigned int avr_vfs_size(node)
unsigned char node;
{
  if (node >= VFS_DYNAMIC_BASE &&
      node < VFS_DYNAMIC_BASE + AVR_FLASHFS_SLOT_COUNT)
	return(avr_flashfs_size(node - VFS_DYNAMIC_BASE));
  if (node >= VFS_NODE_COUNT) return(0);
  return(pgm_read_word(&vfs_nodes[node].size));
}

static int component_matches(node, component, length)
unsigned char node;
const char *component;
unsigned char length;
{
  PGM_P name = node_name(node);
  unsigned char i;

  for (i = 0; i < length; i++) {
	if (pgm_read_byte(name + i) != (unsigned char)component[i]) return(0);
  }
  return(pgm_read_byte(name + length) == '\0');
}

int avr_vfs_lookup(cwd, path)
unsigned char cwd;
const char *path;
{
  unsigned char current, length, child, i;
  const char *p;
  int found, slot;
  unsigned char parent;

  if (path == 0) return(-1);
  if (cwd >= VFS_NODE_COUNT || avr_vfs_type(cwd) != AVR_VFS_DIRECTORY)
	return(-1);
  current = (*path == '/' ? AVR_VFS_ROOT : cwd);
  p = path;

  while (*p != '\0') {
	while (*p == '/') p++;
	if (*p == '\0') break;
	length = 0;
	while (*p != '\0' && *p != '/') {
		if (length >= sizeof(vfs_component) - 1) return(-1);
		vfs_component[length++] = *p++;
	}
	vfs_component[length] = '\0';

	if (length == 1 && vfs_component[0] == '.') continue;
	if (length == 2 && vfs_component[0] == '.' &&
	    vfs_component[1] == '.') {
		current = node_parent(current);
		continue;
	}
	if (avr_vfs_type(current) != AVR_VFS_DIRECTORY) return(-1);

	found = 0;
	for (i = 1; i < VFS_NODE_COUNT; i++) {
		child = (unsigned char)i;
		if (node_parent(child) == current &&
		    component_matches(child, vfs_component, length)) {
			current = child;
			found = 1;
			break;
		}
	}
	if (!found && avr_flashfs_ready() &&
	    (current == VFS_TMP_NODE ||
	     (current >= VFS_DYNAMIC_BASE &&
	      current < VFS_DYNAMIC_BASE + AVR_FLASHFS_SLOT_COUNT))) {
		parent = current == VFS_TMP_NODE ?
			 AVR_FLASHFS_ROOT_PARENT :
			 current - VFS_DYNAMIC_BASE;
		slot = avr_flashfs_find(parent, vfs_component);
		if (slot >= 0) {
			current = VFS_DYNAMIC_BASE + slot;
			found = 1;
		}
	}
	if (!found) return(-1);
  }
  return(current);
}

int avr_vfs_readdir(directory, cursor)
unsigned char directory;
unsigned char *cursor;
{
  unsigned char node, parent;

  if (cursor == 0 || avr_vfs_type(directory) != AVR_VFS_DIRECTORY)
	return(-1);
  while (*cursor < VFS_NODE_COUNT) {
	node = (*cursor)++;
	if (node != AVR_VFS_ROOT && node_parent(node) == directory)
		return(node);
  }
  if (!avr_flashfs_ready() ||
      (directory != VFS_TMP_NODE &&
       (directory < VFS_DYNAMIC_BASE ||
	directory >= VFS_DYNAMIC_BASE + AVR_FLASHFS_SLOT_COUNT)))
	return(-1);
  parent = directory == VFS_TMP_NODE ? AVR_FLASHFS_ROOT_PARENT :
	   directory - VFS_DYNAMIC_BASE;
  if (*cursor < VFS_DYNAMIC_BASE) *cursor = VFS_DYNAMIC_BASE;
  while (*cursor < VFS_DYNAMIC_BASE + AVR_FLASHFS_SLOT_COUNT) {
	node = (*cursor)++;
	if (avr_vfs_type(node) != 0 && avr_flashfs_parent(
	    node - VFS_DYNAMIC_BASE) == parent) return(node);
  }
  return(-1);
}

int avr_vfs_name(node, name, capacity)
unsigned char node;
char *name;
unsigned char capacity;
{
  PGM_P source;
  unsigned char i;

  if (name == 0 || capacity == 0) return(-1);
  if (node >= VFS_DYNAMIC_BASE &&
      node < VFS_DYNAMIC_BASE + AVR_FLASHFS_SLOT_COUNT)
	return(avr_flashfs_name(node - VFS_DYNAMIC_BASE, name, capacity));
  if (node >= VFS_NODE_COUNT) return(-1);
  source = node_name(node);
  for (i = 0; i < capacity - 1; i++) {
	name[i] = pgm_read_byte(source + i);
	if (name[i] == '\0') return(0);
  }
  name[capacity - 1] = '\0';
  return(-1);
}

unsigned int avr_vfs_read(node, offset, buffer, count)
unsigned char node;
unsigned int offset;
char *buffer;
unsigned char count;
{
  PGM_P data;
  unsigned int size, i;

  if (buffer == 0 || avr_vfs_type(node) != AVR_VFS_FILE) return(0);
  if (node >= VFS_DYNAMIC_BASE &&
      node < VFS_DYNAMIC_BASE + AVR_FLASHFS_SLOT_COUNT)
	return(avr_flashfs_read(node - VFS_DYNAMIC_BASE, offset,
				buffer, count));
  if (node >= VFS_NODE_COUNT) return(0);
  size = avr_vfs_size(node);
  if (offset >= size) return(0);
  if (count > size - offset) count = size - offset;
  data = (PGM_P)pgm_read_ptr(&vfs_nodes[node].data);
  for (i = 0; i < count; i++)
	buffer[i] = pgm_read_byte(data + offset + i);
  return(count);
}

int avr_vfs_path(node, path, capacity)
unsigned char node;
char *path;
unsigned char capacity;
{
  unsigned char depth, i, used, j;

  if (avr_vfs_type(node) == 0 || path == 0 || capacity < 2) return(-1);
  depth = 0;
  while (node != AVR_VFS_ROOT && depth < sizeof(vfs_path_chain)) {
	vfs_path_chain[depth++] = node;
	node = node_parent(node);
  }
  if (node != AVR_VFS_ROOT) return(-1);
  if (depth == 0) {
	path[0] = '/';
	path[1] = '\0';
	return(0);
  }

  used = 0;
  for (i = depth; i > 0; i--) {
	if (used + 1 >= capacity ||
	    avr_vfs_name(vfs_path_chain[i - 1], vfs_path_name,
			 sizeof(vfs_path_name)) != 0) return(-1);
	path[used++] = '/';
	for (j = 0; vfs_path_name[j] != '\0'; j++) {
		if (used + 1 >= capacity) return(-1);
		path[used++] = vfs_path_name[j];
	}
  }
  path[used] = '\0';
  return(0);
}

static int writable_target(cwd, path)
unsigned char cwd;
const char *path;
{
  const char *p, *last_slash, *name;
  unsigned int prefix_length;
  unsigned char length, i;
  int parent;

  if (path == 0 || path[0] == '\0') return(AVR_FS_BAD_NAME);
  last_slash = 0;
  for (p = path; *p != '\0'; p++)
	if (*p == '/') last_slash = p;
  if (last_slash == 0) {
	parent = cwd;
	name = path;
  } else {
	name = last_slash + 1;
	prefix_length = last_slash - path;
	if (prefix_length == 0) {
		parent = AVR_VFS_ROOT;
	} else {
		if (prefix_length >= sizeof(vfs_parent_path))
			return(AVR_FS_BAD_NAME);
		for (i = 0; i < prefix_length; i++)
			vfs_parent_path[i] = path[i];
		vfs_parent_path[prefix_length] = '\0';
		parent = avr_vfs_lookup(cwd, vfs_parent_path);
	}
  }
  if (parent < 0) return(AVR_FS_NOT_FOUND);
  if (avr_vfs_type(parent) != AVR_VFS_DIRECTORY)
	return(AVR_FS_NOT_DIRECTORY);
  if (parent == VFS_TMP_NODE) {
	vfs_target_parent = AVR_FLASHFS_ROOT_PARENT;
  } else if (parent >= VFS_DYNAMIC_BASE &&
	     parent < VFS_DYNAMIC_BASE + AVR_FLASHFS_SLOT_COUNT) {
	vfs_target_parent = parent - VFS_DYNAMIC_BASE;
  } else {
	return(AVR_VFS_READ_ONLY);
  }
  if (*name == '\0') return(AVR_FS_BAD_NAME);
  length = 0;
  while (name[length] != '\0') {
	if (length >= sizeof(vfs_target_name) - 1 || name[length] == '/')
		return(AVR_FS_BAD_NAME);
	vfs_target_name[length] = name[length];
	length++;
  }
  if (length == 0) return(AVR_FS_BAD_NAME);
  vfs_target_name[length] = '\0';
  return(AVR_FS_OK);
}

int avr_vfs_mount()
{
  return(avr_flashfs_mount());
}

int avr_vfs_storage_ready()
{
  return(avr_flashfs_ready());
}

int avr_vfs_format()
{
  return(avr_flashfs_format());
}

unsigned char avr_vfs_used_slots()
{
  return(avr_flashfs_used_slots());
}

unsigned char avr_vfs_free_slots()
{
  return(AVR_FLASHFS_SLOT_COUNT - avr_flashfs_used_slots());
}

int avr_vfs_create_file(cwd, path, data, size)
unsigned char cwd;
const char *path;
const char *data;
unsigned char size;
{
  int result;

  result = writable_target(cwd, path);
  if (result != AVR_FS_OK) return(result);
  if (!avr_flashfs_ready()) return(AVR_FS_UNFORMATTED);
  return(avr_flashfs_create_file(vfs_target_parent, vfs_target_name,
				 data, size));
}

int avr_vfs_replace_file(cwd, path, data, size)
unsigned char cwd;
const char *path;
const char *data;
unsigned char size;
{
  int result;

  result = writable_target(cwd, path);
  if (result != AVR_FS_OK) return(result);
  if (!avr_flashfs_ready()) return(AVR_FS_UNFORMATTED);
  return(avr_flashfs_replace_file(vfs_target_parent, vfs_target_name,
				  data, size));
}

int avr_vfs_touch(cwd, path)
unsigned char cwd;
const char *path;
{
  int node;

  node = avr_vfs_lookup(cwd, path);
  if (node >= 0) {
	if (avr_vfs_type(node) == AVR_VFS_DIRECTORY)
		return(AVR_FS_IS_DIRECTORY);
	if (node < VFS_DYNAMIC_BASE) return(AVR_VFS_READ_ONLY);
	return(AVR_FS_OK);
  }
  return(avr_vfs_create_file(cwd, path, 0, 0));
}

int avr_vfs_mkdir(cwd, path)
unsigned char cwd;
const char *path;
{
  int result;

  if (avr_vfs_lookup(cwd, path) >= 0) return(AVR_FS_EXISTS);
  result = writable_target(cwd, path);
  if (result != AVR_FS_OK) return(result);
  if (!avr_flashfs_ready()) return(AVR_FS_UNFORMATTED);
  return(avr_flashfs_create_directory(vfs_target_parent,
				      vfs_target_name));
}

int avr_vfs_unlink(cwd, path)
unsigned char cwd;
const char *path;
{
  int result, slot;

  result = writable_target(cwd, path);
  if (result != AVR_FS_OK) return(result);
  if (!avr_flashfs_ready()) return(AVR_FS_UNFORMATTED);
  slot = avr_flashfs_find(vfs_target_parent, vfs_target_name);
  if (slot < 0) return(AVR_FS_NOT_FOUND);
  if (avr_flashfs_type(slot) == AVR_FS_TYPE_DIRECTORY)
	return(AVR_FS_IS_DIRECTORY);
  return(avr_flashfs_delete(slot));
}

int avr_vfs_rmdir(cwd, path)
unsigned char cwd;
const char *path;
{
  int result, slot;

  result = writable_target(cwd, path);
  if (result != AVR_FS_OK) return(result);
  if (!avr_flashfs_ready()) return(AVR_FS_UNFORMATTED);
  slot = avr_flashfs_find(vfs_target_parent, vfs_target_name);
  if (slot < 0) return(AVR_FS_NOT_FOUND);
  if (avr_flashfs_type(slot) != AVR_FS_TYPE_DIRECTORY)
	return(AVR_FS_NOT_DIRECTORY);
  return(avr_flashfs_delete(slot));
}

int avr_vfs_rename(cwd, source, destination)
unsigned char cwd;
const char *source;
const char *destination;
{
  int source_node, source_slot, destination_slot, result;

  source_node = avr_vfs_lookup(cwd, source);
  if (source_node < 0) return(AVR_FS_NOT_FOUND);
  if (source_node < VFS_DYNAMIC_BASE ||
      source_node >= VFS_DYNAMIC_BASE + AVR_FLASHFS_SLOT_COUNT)
	return(AVR_VFS_READ_ONLY);
  if (!avr_flashfs_ready()) return(AVR_FS_UNFORMATTED);
  source_slot = source_node - VFS_DYNAMIC_BASE;
  result = writable_target(cwd, destination);
  if (result != AVR_FS_OK) return(result);
  destination_slot = avr_flashfs_find(vfs_target_parent, vfs_target_name);
  if (destination_slot >= 0 && destination_slot != source_slot)
	return(AVR_FS_EXISTS);
  return(avr_flashfs_rename(source_slot, vfs_target_parent,
			    vfs_target_name));
}
