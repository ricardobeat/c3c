// Copyright (c) 2019 Christoffer Lerno. All rights reserved.
// Use of this source code is governed by the GNU LGPLv3.0 license
// a copy of which can be found in the LICENSE file.

#include <sys/stat.h>
#include "compiler_internal.h"

static const size_t LEXER_FILES_START_CAPACITY = 128;


File *source_file_by_id(FileId file)
{
	if (file == STDIN_FILE_ID) return &stdin_file;
	ASSERT(file < vec_size(compiler.context.loaded_sources));
	return compiler.context.loaded_sources[file];
}

static const char *path_in_dir(const char *path, const char *dir)
{
	char full_dir[PATH_MAX + 1];
	if (!dir || !realpath(dir, full_dir)) return NULL;
	return file_path_relative_to(path, full_dir);
}

// Keep the file stem readable. Qualify it by its logical directory, never by the
// file contents or by the other files that happen to be in this compilation.
const char *source_file_symbol_path(File *file)
{
	if (file->symbol_path) return file->symbol_path;
	const char *path = path_in_dir(file->full_path, compiler.context.lib_dir);
	if (path) path = str_printf("std:%s", path);
	FOREACH(Library *, library, compiler.build.library_list)
	{
		if (path) break;
		path = path_in_dir(file->full_path, library->dir);
		if (path) path = str_printf("lib:%s:%s", library->provides, path);
	}
	if (!path) path = path_in_dir(file->full_path, compiler.build.project_dir ? compiler.build.project_dir : compiler.base_dir);
	if (!path) path = file->full_path;
	const char *stem = strrchr(path, '/');
	stem = stem ? stem + 1 : path;
	size_t len = strlen(stem);
	if (str_has_suffix(stem, ".c3")) len -= 3;
	scratch_buffer_push();
	scratch_buffer_clear();
	if (stem != path) scratch_buffer_printf("p%.32s.", sha256_hex(path, stem - path));
	for (size_t i = 0; i < len; i++)
	{
		unsigned char c = stem[i];
		if (char_is_alphanum_(c) || c == '.') scratch_buffer_append_char(c);
		else scratch_buffer_printf("$%02x", (unsigned)c);
	}
	file->symbol_path = scratch_buffer_copy();
	scratch_buffer_pop();
	return file->symbol_path;
}

File *source_file_text_load(const char *filename, char *content)
{
	File *file = CALLOCS(File);
	file->file_id = vec_size(compiler.context.loaded_sources);
	file->kind = FILE_KIND_TEXT;
	file->full_path = str_copy(filename, strlen(filename));
	file->content_len = file_clean_buffer(content, filename, strlen(content));
	file->contents = content;
	file->name = (char *)file->full_path;
	file->dir_path = str_copy("", 0);
	vec_add(compiler.context.loaded_sources, file);
	return file;

}

File *source_file_generate(const char *filename)
{
	File *file = CALLOCS(File);
	file->file_id = vec_size(compiler.context.loaded_sources);
	file->kind = FILE_KIND_GENERATED;
	file->full_path = "<generated>";
	file->contents = "";
	file->name = str_dup(filename);
	file->dir_path = "";
	file->content_len = 0;
	vec_add(compiler.context.loaded_sources, file);
	return file;
}

File *source_file_load(const char *filename, bool *already_loaded, const char **error)
{
	if (already_loaded) *already_loaded = false;
	if (!compiler.context.loaded_sources) compiler.context.loaded_sources = VECNEW(File*, LEXER_FILES_START_CAPACITY);

	char* full_path = malloc_arena(PATH_MAX + 1);

	if (!realpath(filename, full_path))
	{
		*error = str_printf("Failed to resolve %s", filename);
		return NULL;
	}

	FOREACH(File *, file, compiler.context.loaded_sources)
	{
		if (strcmp(file->full_path, full_path) == 0)
		{
			if (already_loaded) *already_loaded = true;
			return file;
		}
	}
	if (vec_size(compiler.context.loaded_sources) == MAX_COMMAND_LINE_FILES)
	{
		*error = str_printf("Exceeded max number of files %d", MAX_COMMAND_LINE_FILES);
		return NULL;
	}

	size_t size;
	const char* source_text = file_read_all(filename, &size);
	File *file = CALLOCS(File);
	file->file_id = vec_size(compiler.context.loaded_sources);
	file->kind = FILE_KIND_SOURCE;
	file->full_path = full_path;
	file->contents = source_text;
	file->content_len = size;
	file_get_dir_and_filename_from_full(file->full_path, &file->name, &file->dir_path);
	vec_add(compiler.context.loaded_sources, file);
	return file;
}


