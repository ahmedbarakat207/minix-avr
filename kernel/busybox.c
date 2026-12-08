#include "vfs.h"

#include <avr/pgmspace.h>

extern int putc(char c);

static char applet_name_buffer[12];
static char applet_file_buffer[16];
static char applet_pwd_buffer[AVR_VFS_PATH_SIZE];
static char vi_path[AVR_VFS_PATH_SIZE];
static char vi_command[4];
static PGM_P vi_message;
static unsigned char vi_active, vi_insert_mode, vi_command_mode;
static unsigned char vi_pending_delete, vi_dirty, vi_is_new;
static unsigned char vi_length, vi_position, vi_command_length, vi_cwd;

static void print(text)
const char *text;
{
  while (*text != '\0') putc(*text++);
}

static void print_flash(text)
PGM_P text;
{
  char c;

  while ((c = pgm_read_byte(text++)) != '\0') putc(c);
}

static int equals_flash(left, right)
const char *left;
PGM_P right;
{
  char c;

  while (*left != '\0') {
	c = pgm_read_byte(right++);
	if (*left++ != c) return(0);
  }
  return(pgm_read_byte(right) == '\0');
}

static int list_option(text)
const char *text;
{
  return(text[0] == '-' && text[1] == '-' && text[2] == 'l' &&
	 text[3] == 'i' && text[4] == 's' && text[5] == 't' &&
	 text[6] == '\0');
}

static void print_error(applet, path, reason)
PGM_P applet;
const char *path;
PGM_P reason;
{
  print_flash(applet);
  print_flash(PSTR(": "));
  print(path);
  print_flash(PSTR(": "));
  print_flash(reason);
  putc('\n');
}

static void print_fs_error(applet, path, error)
PGM_P applet;
const char *path;
int error;
{
  PGM_P reason;

  if (error == AVR_FS_UNFORMATTED)
	reason = PSTR("flash filesystem not formatted; run mkfs --yes");
  else if (error == AVR_FS_NOT_FOUND)
	reason = PSTR("not found");
  else if (error == AVR_FS_EXISTS)
	reason = PSTR("file exists");
  else if (error == AVR_FS_NO_SPACE)
	reason = PSTR("flash filesystem full");
  else if (error == AVR_FS_TOO_LARGE)
	reason = PSTR("file too large");
  else if (error == AVR_FS_BAD_NAME)
	reason = PSTR("invalid path or name");
  else if (error == AVR_FS_IO)
	reason = PSTR("flash I/O failed");
  else if (error == AVR_FS_IS_DIRECTORY)
	reason = PSTR("is a directory");
  else if (error == AVR_FS_NOT_DIRECTORY)
	reason = PSTR("not a directory");
  else if (error == AVR_FS_NOT_EMPTY)
	reason = PSTR("directory not empty");
  else if (error == AVR_FS_BAD_PATH)
	reason = PSTR("invalid directory move");
  else if (error == AVR_VFS_READ_ONLY)
	reason = PSTR("read-only system path");
  else
	reason = PSTR("filesystem error");
  print_error(applet, path, reason);
}

static void print_number(value)
unsigned char value;
{
  if (value >= 100) putc('0' + value / 100);
  if (value >= 10) putc('0' + (value / 10) % 10);
  putc('0' + value % 10);
}

static void vi_cursor(row, column)
unsigned char row;
unsigned char column;
{
  putc('\033');
  putc('[');
  print_number(row);
  putc(';');
  print_number(column);
  putc('H');
}

static void vi_render()
{
  unsigned char i, row, column, cursor_row, cursor_column;

  cursor_row = 2;
  cursor_column = 1;
  putc('\033');
  print_flash(PSTR("[2J"));
  putc('\033');
  print_flash(PSTR("[H"));
  print_flash(PSTR("vi "));
  print(vi_path);
  putc('\r');
  putc('\n');

  row = 2;
  column = 1;
  for (i = 0; i <= vi_length; i++) {
	if (i == vi_position) {
		cursor_row = row;
		cursor_column = column;
	}
	if (i == vi_length) break;
	if (avr_flashfs_data_buffer[i] == '\n') {
		putc('\r');
		putc('\n');
		row++;
		column = 1;
	} else {
		putc(avr_flashfs_data_buffer[i]);
		column++;
	}
  }

  putc('\r');
  putc('\n');
  if (vi_command_mode) {
	print_flash(PSTR(":"));
	for (i = 0; i < vi_command_length; i++) putc(vi_command[i]);
	cursor_row = row + 1;
	cursor_column = vi_command_length + 2;
  } else {
	if (vi_insert_mode)
		print_flash(PSTR("-- INSERT --"));
	else
		print_flash(PSTR("-- NORMAL --"));
	if (pgm_read_byte(vi_message) != '\0') {
		print_flash(PSTR(" "));
		print_flash(vi_message);
	}
  }
  vi_cursor(cursor_row, cursor_column);
}

static unsigned char vi_line_start(position)
unsigned char position;
{
  while (position > 0 &&
	 avr_flashfs_data_buffer[position - 1] != '\n') position--;
  return(position);
}

static void vi_insert_byte(value)
char value;
{
  unsigned char i;

  if (vi_length >= AVR_FLASHFS_FILE_SIZE) {
	vi_message = PSTR("file full (112 bytes)");
	return;
  }
  for (i = vi_length; i > vi_position; i--)
	avr_flashfs_data_buffer[i] = avr_flashfs_data_buffer[i - 1];
  avr_flashfs_data_buffer[vi_position++] = value;
  vi_length++;
  vi_dirty = 1;
  vi_message = PSTR("");
}

static void vi_delete_range(start, end)
unsigned char start;
unsigned char end;
{
  unsigned char i;

  if (end <= start) return;
  for (i = start; i + (end - start) < vi_length; i++)
	avr_flashfs_data_buffer[i] =
		avr_flashfs_data_buffer[i + (end - start)];
  vi_length -= end - start;
  vi_position = start;
  vi_dirty = 1;
}

static void vi_delete_line()
{
  unsigned char start, end;

  start = vi_line_start(vi_position);
  end = vi_position;
  while (end < vi_length && avr_flashfs_data_buffer[end] != '\n') end++;
  if (end < vi_length)
	end++;
  else if (start > 0)
	start--;
  vi_delete_range(start, end);
}

static void vi_move_vertical(up)
int up;
{
  unsigned char start, column, target, end;

  start = vi_line_start(vi_position);
  column = vi_position - start;
  if (!up) {
	target = vi_position;
	while (target < vi_length &&
	       avr_flashfs_data_buffer[target] != '\n') target++;
	if (target == vi_length) return;
	target++;
	end = target;
	while (end < vi_length && avr_flashfs_data_buffer[end] != '\n') end++;
	if (target + column < end) vi_position = target + column;
	else vi_position = end;
  } else {
	if (start == 0) return;
	end = start - 1;
	target = end;
	while (target > 0 && avr_flashfs_data_buffer[target - 1] != '\n')
		target--;
	if (target + column < end) vi_position = target + column;
	else vi_position = end;
  }
}

static int vi_save()
{
  int result;

  if (vi_is_new)
	result = avr_vfs_create_file(vi_cwd, vi_path,
				     avr_flashfs_data_buffer, vi_length);
  else
	result = avr_vfs_replace_file(vi_cwd, vi_path,
				      avr_flashfs_data_buffer, vi_length);
  if (result == AVR_FS_OK) {
	vi_is_new = 0;
	vi_dirty = 0;
	vi_message = PSTR("written");
	return(0);
  }
  if (result == AVR_FS_IO)
	vi_message = PSTR("flash I/O failed");
  else if (result == AVR_FS_UNFORMATTED)
	vi_message = PSTR("filesystem not formatted");
  else if (result == AVR_VFS_READ_ONLY)
	vi_message = PSTR("read-only system path");
  else if (result == AVR_FS_NO_SPACE)
	vi_message = PSTR("filesystem full");
  else if (result == AVR_FS_TOO_LARGE)
	vi_message = PSTR("file too large");
  else
	vi_message = PSTR("write failed");
  return(result);
}

static void vi_close()
{
  vi_active = 0;
  vi_insert_mode = 0;
  vi_command_mode = 0;
  putc('\r');
  putc('\n');
}

static void vi_execute_command()
{
  int result;

  vi_command_mode = 0;
  vi_message = PSTR("");
  if (vi_command_length == 1 && vi_command[0] == 'w') {
	(void)vi_save();
  } else if (vi_command_length == 2 && vi_command[0] == 'w' &&
	     vi_command[1] == 'q') {
	result = vi_save();
	if (result == AVR_FS_OK) {
		vi_close();
		return;
	}
  } else if (vi_command_length == 1 && vi_command[0] == 'q') {
	if (vi_dirty)
		vi_message = PSTR("unsaved changes; use :q!");
	else {
		vi_close();
		return;
	}
  } else if (vi_command_length == 2 && vi_command[0] == 'q' &&
	     vi_command[1] == '!') {
	vi_close();
	return;
  } else {
	vi_message = PSTR("unknown command");
  }
  vi_command_length = 0;
}

static int applet_vi(argc, argv, cwd)
int argc;
char **argv;
unsigned char cwd;
{
  unsigned char i, size;
  int node;

  if (argc != 2) {
	print_flash(PSTR("usage: vi FILE\n"));
	return(1);
  }
  for (i = 0; argv[1][i] != '\0'; i++) {
	if (i >= sizeof(vi_path) - 1) {
		print_fs_error(PSTR("vi"), argv[1], AVR_FS_BAD_NAME);
		return(1);
	}
	vi_path[i] = argv[1][i];
  }
  vi_path[i] = '\0';
  node = avr_vfs_lookup(cwd, vi_path);
  if (node < 0) {
	if (!avr_vfs_storage_ready()) {
		print_fs_error(PSTR("vi"), vi_path, AVR_FS_UNFORMATTED);
		return(1);
	}
	vi_is_new = 1;
	vi_length = 0;
  } else {
	if (avr_vfs_type((unsigned char)node) != AVR_VFS_FILE) {
		print_error(PSTR("vi"), vi_path,
			    PSTR("not a regular file"));
		return(1);
	}
	size = avr_vfs_size((unsigned char)node);
	if (size > AVR_FLASHFS_FILE_SIZE) {
		print_fs_error(PSTR("vi"), vi_path, AVR_FS_TOO_LARGE);
		return(1);
	}
	if (avr_vfs_read((unsigned char)node, 0,
			 avr_flashfs_data_buffer, size) != size) {
		print_error(PSTR("vi"), vi_path, PSTR("read failed"));
		return(1);
	}
	vi_is_new = 0;
	vi_length = size;
  }
  vi_cwd = cwd;
  vi_position = 0;
  vi_command_length = 0;
  vi_insert_mode = 0;
  vi_command_mode = 0;
  vi_pending_delete = 0;
  vi_dirty = 0;
  vi_message = PSTR("");
  vi_active = 1;
  vi_render();
  return(0);
}

int avr_busybox_vi_active()
{
  return(vi_active);
}

void avr_busybox_vi_char(ch)
char ch;
{
  unsigned char end;

  if (!vi_active) return;
  vi_message = PSTR("");
  if (vi_command_mode) {
	if (ch == '\r' || ch == '\n') {
		vi_execute_command();
		if (vi_active) vi_render();
		return;
	}
	if (ch == '\033') {
		vi_command_mode = 0;
		vi_command_length = 0;
		vi_render();
		return;
	}
	if (ch == '\b' || ch == 127) {
		if (vi_command_length > 0) vi_command_length--;
	} else if (ch >= ' ' && ch <= '~' &&
		   vi_command_length < sizeof(vi_command)) {
		vi_command[vi_command_length++] = ch;
	}
	vi_render();
	return;
  }
  if (vi_insert_mode) {
	if (ch == '\033') {
		vi_insert_mode = 0;
	} else if (ch == '\b' || ch == 127) {
		if (vi_position > 0) {
			vi_position--;
			vi_delete_range(vi_position, vi_position + 1);
		}
	} else if (ch == '\r' || ch == '\n') {
		vi_insert_byte('\n');
	} else if (ch >= ' ' && ch <= '~') {
		vi_insert_byte(ch);
	}
	vi_render();
	return;
  }

  if (vi_pending_delete) {
	vi_pending_delete = 0;
	if (ch == 'd') {
		vi_delete_line();
		vi_render();
		return;
	}
  }
  if (ch == ':') {
	vi_command_mode = 1;
	vi_command_length = 0;
  } else if (ch == 'i') {
	vi_insert_mode = 1;
  } else if (ch == 'a') {
	if (vi_position < vi_length) vi_position++;
	vi_insert_mode = 1;
  } else if (ch == 'o') {
	end = vi_position;
	while (end < vi_length && avr_flashfs_data_buffer[end] != '\n') end++;
	if (end < vi_length) end++;
	vi_position = end;
	vi_insert_byte('\n');
	vi_insert_mode = 1;
  } else if (ch == 'h') {
	if (vi_position > 0) vi_position--;
  } else if (ch == 'l') {
	if (vi_position < vi_length) vi_position++;
  } else if (ch == 'j') {
	vi_move_vertical(0);
  } else if (ch == 'k') {
	vi_move_vertical(1);
  } else if (ch == '0') {
	vi_position = vi_line_start(vi_position);
  } else if (ch == '$') {
	end = vi_position;
	while (end < vi_length && avr_flashfs_data_buffer[end] != '\n')
		end++;
	vi_position = end;
  } else if (ch == 'x') {
	if (vi_position < vi_length)
		vi_delete_range(vi_position, vi_position + 1);
  } else if (ch == 'd') {
	vi_pending_delete = 1;
  }
  vi_render();
}

static int applet_ls(argc, argv, cwd)
int argc;
char **argv;
unsigned char cwd;
{
  unsigned char arg, cursor, child, type;
  int node, errors;
  const char *path;

  errors = 0;
  for (arg = 1; arg < (argc == 1 ? 2 : argc); arg++) {
	path = (argc == 1 ? "." : argv[arg]);
	node = avr_vfs_lookup(cwd, path);
	if (node < 0) {
		print_error(PSTR("ls"), path, PSTR("not found"));
		errors = 1;
		continue;
	}
	type = avr_vfs_type((unsigned char)node);
	if (type != AVR_VFS_DIRECTORY) {
		if (avr_vfs_name((unsigned char)node, applet_name_buffer,
				 sizeof(applet_name_buffer)) != 0)
			continue;
		print(applet_name_buffer);
		if (type == AVR_VFS_APPLET) putc('*');
		putc('\n');
		continue;
	}
	cursor = 0;
	while ((child = avr_vfs_readdir((unsigned char)node, &cursor)) !=
	       (unsigned char)-1) {
		if (avr_vfs_name(child, applet_name_buffer,
				 sizeof(applet_name_buffer)) != 0) continue;
		print(applet_name_buffer);
		type = avr_vfs_type(child);
		if (type == AVR_VFS_DIRECTORY) putc('/');
		else if (type == AVR_VFS_APPLET) putc('*');
		putc('\n');
	}
  }
  return(errors);
}

static int applet_cat(argc, argv, cwd)
int argc;
char **argv;
unsigned char cwd;
{
  unsigned char arg, count, i;
  unsigned int offset, size, read_count;
  int node, errors;

  if (argc < 2) {
	print_flash(PSTR("cat: missing file operand\n"));
	return(1);
  }
  errors = 0;
  for (arg = 1; arg < argc; arg++) {
	node = avr_vfs_lookup(cwd, argv[arg]);
	if (node < 0) {
		print_error(PSTR("cat"), argv[arg], PSTR("not found"));
		errors = 1;
		continue;
	}
	if (avr_vfs_type((unsigned char)node) != AVR_VFS_FILE) {
		print_error(PSTR("cat"), argv[arg], PSTR("not a regular file"));
		errors = 1;
		continue;
	}
	size = avr_vfs_size((unsigned char)node);
	offset = 0;
	while (offset < size) {
		count = sizeof(applet_file_buffer);
		read_count = avr_vfs_read((unsigned char)node, offset,
					  applet_file_buffer, count);
		if (read_count == 0) break;
		for (i = 0; i < read_count; i++) putc(applet_file_buffer[i]);
		offset += read_count;
	}
  }
  return(errors);
}

static int applet_pwd(cwd)
unsigned char cwd;
{
  if (avr_vfs_path(cwd, applet_pwd_buffer,
		   sizeof(applet_pwd_buffer)) != 0) {
	print_flash(PSTR("pwd: path too long\n"));
	return(1);
  }
  print(applet_pwd_buffer);
  putc('\n');
  return(0);
}

static int applet_echo(argc, argv)
int argc;
char **argv;
{
  unsigned char i, first;
  int newline;

  first = 1;
  i = 1;
  newline = 1;
  if (argc > 1 && equals_flash(argv[1], PSTR("-n"))) {
	i = 2;
	newline = 0;
  }
  while (i < argc) {
	if (!first) putc(' ');
	print(argv[i]);
	first = 0;
	i++;
  }
  if (newline) putc('\n');
  return(0);
}

static int applet_uname(argc, argv)
int argc;
char **argv;
{
  unsigned char arg, i, fields;
  char option;
  int first;

  fields = 0;
  if (argc == 1) fields = 1;
  for (arg = 1; arg < argc; arg++) {
	if (equals_flash(argv[arg], PSTR("-a"))) {
		fields = 0x3F;
		continue;
	}
	if (argv[arg][0] != '-') {
		print_flash(PSTR("uname: invalid argument\n"));
		return(1);
	}
	for (i = 1; argv[arg][i] != '\0'; i++) {
		option = argv[arg][i];
		if (option == 's') fields |= 0x01;
		else if (option == 'n') fields |= 0x02;
		else if (option == 'r') fields |= 0x04;
		else if (option == 'v') fields |= 0x08;
		else if (option == 'm') fields |= 0x10;
		else if (option == 'o') fields |= 0x20;
		else {
			print_flash(PSTR("uname: unsupported option\n"));
			return(1);
		}
	}
  }
  if (fields == 0) fields = 1;

  first = 1;
  if (fields & 0x01) {
	if (!first) putc(' ');
	print_flash(PSTR("MINIX"));
	first = 0;
  }
  if (fields & 0x02) {
	if (!first) putc(' ');
	print_flash(PSTR("minix-uno"));
	first = 0;
  }
  if (fields & 0x04) {
	if (!first) putc(' ');
	print_flash(PSTR("1.0-avr"));
	first = 0;
  }
  if (fields & 0x08) {
	if (!first) putc(' ');
	print_flash(PSTR("MINIX1-AVR"));
	first = 0;
  }
  if (fields & 0x10) {
	if (!first) putc(' ');
	print_flash(PSTR("avr"));
	first = 0;
  }
  if (fields & 0x20) {
	if (!first) putc(' ');
	print_flash(PSTR("MINIX"));
  }
  putc('\n');
  return(0);
}

static int applet_rm(argc, argv, cwd)
int argc;
char **argv;
unsigned char cwd;
{
  unsigned char arg, first;
  int result, errors, force;

  arg = 1;
  force = 0;
  if (arg < argc && equals_flash(argv[arg], PSTR("-f"))) {
	force = 1;
	arg++;
  }
  if (arg == argc) {
	print_flash(PSTR("rm: missing file operand\n"));
	return(1);
  }
  errors = 0;
  for (first = arg; first < argc; first++) {
	result = avr_vfs_unlink(cwd, argv[first]);
	if (result == AVR_FS_OK) continue;
	if (force && result == AVR_FS_NOT_FOUND) continue;
	print_fs_error(PSTR("rm"), argv[first], result);
	errors = 1;
  }
  return(errors);
}

static int applet_mv(argc, argv, cwd)
int argc;
char **argv;
unsigned char cwd;
{
  int result;

  if (argc != 3) {
	print_flash(PSTR("usage: mv SOURCE DEST\n"));
	return(1);
  }
  result = avr_vfs_rename(cwd, argv[1], argv[2]);
  if (result != AVR_FS_OK) {
	print_fs_error(PSTR("mv"), argv[2], result);
	return(1);
  }
  return(0);
}

static int applet_cp(argc, argv, cwd)
int argc;
char **argv;
unsigned char cwd;
{
  unsigned char size;
  unsigned int read_count;
  int source, destination, result;

  if (argc != 3) {
	print_flash(PSTR("usage: cp SOURCE DEST\n"));
	return(1);
  }
  source = avr_vfs_lookup(cwd, argv[1]);
  if (source < 0) {
	print_fs_error(PSTR("cp"), argv[1], AVR_FS_NOT_FOUND);
	return(1);
  }
  if (avr_vfs_type(source) != AVR_VFS_FILE) {
	print_error(PSTR("cp"), argv[1], PSTR("not a regular file"));
	return(1);
  }
  if (avr_vfs_size(source) > sizeof(avr_flashfs_data_buffer)) {
	print_fs_error(PSTR("cp"), argv[1], AVR_FS_TOO_LARGE);
	return(1);
  }
  size = avr_vfs_size(source);
  read_count = avr_vfs_read(source, 0, avr_flashfs_data_buffer, size);
  if (read_count != size) {
	print_error(PSTR("cp"), argv[1], PSTR("read failed"));
	return(1);
  }
  destination = avr_vfs_lookup(cwd, argv[2]);
  if (destination >= 0) {
	if (avr_vfs_type(destination) != AVR_VFS_FILE) {
		print_error(PSTR("cp"), argv[2],
			    PSTR("not a regular file"));
		return(1);
	}
	result = avr_vfs_replace_file(cwd, argv[2],
				      avr_flashfs_data_buffer, size);
  } else {
	result = avr_vfs_create_file(cwd, argv[2],
				     avr_flashfs_data_buffer, size);
  }
  if (result != AVR_FS_OK) {
	print_fs_error(PSTR("cp"), argv[2], result);
	return(1);
  }
  return(0);
}

static int applet_touch(argc, argv, cwd)
int argc;
char **argv;
unsigned char cwd;
{
  unsigned char arg;
  int result, errors;

  if (argc < 2) {
	print_flash(PSTR("touch: missing file operand\n"));
	return(1);
  }
  errors = 0;
  for (arg = 1; arg < argc; arg++) {
	result = avr_vfs_touch(cwd, argv[arg]);
	if (result != AVR_FS_OK) {
		print_fs_error(PSTR("touch"), argv[arg], result);
		errors = 1;
	}
  }
  return(errors);
}

static int applet_mkdir(argc, argv, cwd)
int argc;
char **argv;
unsigned char cwd;
{
  unsigned char arg;
  int result, errors;

  if (argc < 2) {
	print_flash(PSTR("mkdir: missing operand\n"));
	return(1);
  }
  errors = 0;
  for (arg = 1; arg < argc; arg++) {
	result = avr_vfs_mkdir(cwd, argv[arg]);
	if (result != AVR_FS_OK) {
		print_fs_error(PSTR("mkdir"), argv[arg], result);
		errors = 1;
	}
  }
  return(errors);
}

static int applet_rmdir(argc, argv, cwd)
int argc;
char **argv;
unsigned char cwd;
{
  unsigned char arg;
  int result, errors;

  if (argc < 2) {
	print_flash(PSTR("rmdir: missing operand\n"));
	return(1);
  }
  errors = 0;
  for (arg = 1; arg < argc; arg++) {
	result = avr_vfs_rmdir(cwd, argv[arg]);
	if (result != AVR_FS_OK) {
		print_fs_error(PSTR("rmdir"), argv[arg], result);
		errors = 1;
	}
  }
  return(errors);
}

static int applet_mkfs(argc, argv)
int argc;
char **argv;
{
  int error;

  if (argc != 2 || !equals_flash(argv[1], PSTR("--yes"))) {
	print_flash(PSTR("usage: mkfs --yes (erases reserved flash storage)\n"));
	return(1);
  }
  error = avr_vfs_format();
  if (error != AVR_FS_OK) {
	if (error == AVR_FS_IO)
		print_flash(PSTR("mkfs: flash I/O failed\n"));
	else
		print_flash(PSTR("mkfs: flash filesystem format failed\n"));
	return(1);
  }
  print_flash(PSTR("flash filesystem formatted\n"));
  return(0);
}

static int applet_df()
{
  if (!avr_vfs_storage_ready()) {
	print_flash(PSTR("Flash FS: unformatted (use mkfs --yes)\n"));
	return(0);
  }
  print_flash(PSTR("Flash FS: "));
  print_number(avr_vfs_used_slots());
  putc('/');
  print_number(AVR_FLASHFS_SLOT_COUNT);
  print_flash(PSTR(" slots used, "));
  print_number(avr_vfs_free_slots());
  print_flash(PSTR(" free; 112 bytes maximum per file\n"));
  return(0);
}

static int run_applet(argc, argv, cwd)
int argc;
char **argv;
unsigned char cwd;
{
  if (argc < 1) return(1);
  if (equals_flash(argv[0], PSTR("ls"))) return(applet_ls(argc, argv, cwd));
  if (equals_flash(argv[0], PSTR("cat"))) return(applet_cat(argc, argv, cwd));
  if (equals_flash(argv[0], PSTR("pwd"))) return(applet_pwd(cwd));
  if (equals_flash(argv[0], PSTR("echo"))) return(applet_echo(argc, argv));
  if (equals_flash(argv[0], PSTR("uname"))) return(applet_uname(argc, argv));
  if (equals_flash(argv[0], PSTR("rm"))) return(applet_rm(argc, argv, cwd));
  if (equals_flash(argv[0], PSTR("mv"))) return(applet_mv(argc, argv, cwd));
  if (equals_flash(argv[0], PSTR("cp"))) return(applet_cp(argc, argv, cwd));
  if (equals_flash(argv[0], PSTR("touch")))
	return(applet_touch(argc, argv, cwd));
  if (equals_flash(argv[0], PSTR("mkdir")))
	return(applet_mkdir(argc, argv, cwd));
  if (equals_flash(argv[0], PSTR("rmdir")))
	return(applet_rmdir(argc, argv, cwd));
  if (equals_flash(argv[0], PSTR("vi"))) return(applet_vi(argc, argv, cwd));
  if (equals_flash(argv[0], PSTR("mkfs"))) return(applet_mkfs(argc, argv));
  if (equals_flash(argv[0], PSTR("df"))) return(applet_df());
  print_flash(PSTR("busybox: unknown applet: "));
  print(argv[0]);
  putc('\n');
  return(1);
}

int avr_busybox_run(argc, argv, cwd)
int argc;
char **argv;
unsigned char cwd;
{
  unsigned char cursor, child;
  int bin;

  if (argc < 1) return(1);
  if (!equals_flash(argv[0], PSTR("busybox")))
	return(run_applet(argc, argv, cwd));
  if (argc == 1) {
	print_flash(PSTR("usage: busybox APPLET [ARGS] | busybox --list\n"));
	return(1);
  }
  if (list_option(argv[1])) {
	bin = avr_vfs_lookup(cwd, "/bin");
	if (bin < 0) return(1);
	cursor = 0;
	while ((child = avr_vfs_readdir((unsigned char)bin, &cursor)) !=
	       (unsigned char)-1) {
		if (avr_vfs_type(child) != AVR_VFS_APPLET) continue;
		if (avr_vfs_name(child, applet_name_buffer,
				 sizeof(applet_name_buffer)) != 0) continue;
		print(applet_name_buffer);
		putc('\n');
	}
	return(0);
  }
  return(run_applet(argc - 1, argv + 1, cwd));
}
