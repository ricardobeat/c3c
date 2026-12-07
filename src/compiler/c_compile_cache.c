// Build cache for C sources compiled by cc_compiler.
//
// Each object is stored as <build dir>/cache/c/<key>.o alongside its -MD dependency file <key>.d.
// <key> is the SHA-256 of the cache format, the compiler's --version output, the working
// directory, and the compile command. A cached object is reused when every file in <key>.d is
// older than the object (millisecond resolution on POSIX, seconds on Windows).

#include "compiler_internal.h"
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#if defined(_WIN32)
#include <direct.h>
#include <process.h>
#include <sys/utime.h>
#define getcwd _getcwd
#define getpid _getpid
#define unlink _unlink
#else
#include <sys/time.h>
#include <unistd.h>
#endif

#define CC_CACHE_FORMAT "c3c-c-cache 2"
#define CC_CACHE_MAX_COMPILERS 8

typedef enum
{
	CC_CACHE_UNINIT,
	CC_CACHE_READY,
	CC_CACHE_FAILED,
} CcCacheState;

static CcCacheState cc_cache_state = CC_CACHE_UNINIT;
static char cc_cache_dir[PATH_MAX];
static char cc_cache_cwd[PATH_MAX];

// The --version output of each compiler used in this build.
static struct
{
	const char *cc;
	const char *version;
} cc_cache_compilers[CC_CACHE_MAX_COMPILERS];
static int cc_cache_compiler_count = 0;

// Returns `cc --version` (cached per compiler), or NULL on failure.
// Caller must hold the compiler lock.
static const char *cc_cache_version(const char *cc)
{
	for (int i = 0; i < cc_cache_compiler_count; i++)
	{
		if (str_eq(cc_cache_compilers[i].cc, cc)) return cc_cache_compilers[i].version;
	}
	if (cc_cache_compiler_count == CC_CACHE_MAX_COMPILERS) return NULL;
	char *output = NULL;
	if (!execute_cmd_failable(str_printf("\"%s\" --version", cc), &output, NULL, 0)) output = NULL;
	cc_cache_compilers[cc_cache_compiler_count++] = (typeof(cc_cache_compilers[0])){ cc, output };
	return output;
}

// Initializes the cache on first use and writes `cc --version` to `version` on success.
// Caller must hold the compiler lock.
bool cc_cache_setup(const char *cc, const char **version)
{
	if (compiler.build.build_cache != BUILD_CACHE_ON || !compiler.build.build_dir) return false;
	if (cc_cache_state == CC_CACHE_UNINIT)
	{
		cc_cache_state = CC_CACHE_FAILED;
		int len = snprintf(cc_cache_dir, sizeof(cc_cache_dir), "%s/cache/c", compiler.build.build_dir);
		if (len < 0 || (size_t)len >= sizeof(cc_cache_dir)) return false;
		if (!file_is_dir(cc_cache_dir)) dir_make_recursive(cc_cache_dir);
		if (!file_is_dir(cc_cache_dir)) return false;
		// Part of the key: relative paths in the command resolve against it.
		if (!getcwd(cc_cache_cwd, sizeof(cc_cache_cwd))) return false;
		cc_cache_state = CC_CACHE_READY;
	}
	if (cc_cache_state != CC_CACHE_READY) return false;
	return (*version = cc_cache_version(cc)) != NULL;
}

// Current epoch time in ms, matching cc_cache_mtime_ms's precision.
int64_t cc_cache_now_ms(void)
{
#if defined(_WIN32)
	return (int64_t)time(NULL) * 1000;
#else
	struct timespec ts;
	clock_gettime(CLOCK_REALTIME, &ts);
	return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#endif
}

// Returns `path`'s mtime in ms since the epoch, or -1 on error.
static int64_t cc_cache_mtime_ms(const char *path)
{
	struct stat st;
	if (stat(path, &st) != 0) return -1;
#if defined(_WIN32)
	return (int64_t)st.st_mtime * 1000;
#elif defined(__APPLE__)
	return (int64_t)st.st_mtimespec.tv_sec * 1000 + st.st_mtimespec.tv_nsec / 1000000;
#else
	return (int64_t)st.st_mtim.tv_sec * 1000 + st.st_mtim.tv_nsec / 1000000;
#endif
}

// Sets `path`'s atime and mtime to `ms` milliseconds since the epoch.
static bool cc_cache_set_mtime_ms(const char *path, int64_t ms)
{
#if defined(_WIN32)
	struct _utimbuf times = { (time_t)(ms / 1000), (time_t)(ms / 1000) };
	return _utime(path, &times) == 0;
#else
	struct timeval tv = { .tv_sec = (time_t)(ms / 1000), .tv_usec = (suseconds_t)(ms % 1000 * 1000) };
	struct timeval times[2] = { tv, tv };
	return utimes(path, times) == 0;
#endif
}

static void cc_cache_path(char *out, size_t size, const char *key, const char *suffix)
{
	snprintf(out, size, "%s/%s%s", cc_cache_dir, key, suffix);
}

static bool cc_cache_copy(const char *src, const char *dst)
{
	FILE *in = fopen(src, "rb");
	if (!in) return false;
	FILE *out = fopen(dst, "wb");
	if (!out)
	{
		fclose(in);
		return false;
	}
	char buffer[65536];
	size_t read;
	bool ok = true;
	while ((read = fread(buffer, 1, sizeof(buffer), in)) > 0)
	{
		if (fwrite(buffer, 1, read, out) != read)
		{
			ok = false;
			break;
		}
	}
	if (ferror(in)) ok = false;
	fclose(in);
	if (fclose(out) != 0) ok = false;
	return ok;
}

// Reads `path` into a malloc'd NUL-terminated string, or returns NULL on error.
// Unlike file_read_all, it does not exit on failure or use the arena, so it is thread-safe.
static char *cc_cache_read(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	size_t cap = 4096;
	size_t len = 0;
	char *text = malloc(cap);
	while (text)
	{
		len += fread(text + len, 1, cap - len - 1, f);
		// A short read means end of file or an error.
		if (len < cap - 1) break;
		char *grown = realloc(text, cap *= 2);
		if (!grown) free(text);
		text = grown;
	}
	if (text && ferror(f))
	{
		free(text);
		text = NULL;
	}
	fclose(f);
	if (text) text[len] = 0;
	return text;
}

// Returns true if every file in the make depfile `dep_path` ("o: <file> ...") has mtime < stamp.
// Handles "\" escaping a space or newline, and "$$" for "$".
static bool cc_cache_deps_older(const char *dep_path, int64_t stamp)
{
	char *text = cc_cache_read(dep_path);
	if (!text) return false;
	bool older = false;
	char *c = strstr(text, "o:");
	if (!c) goto DONE;
	c += 2;
	char path[PATH_MAX];
	int files = 0;
	while (true)
	{
		while (*c == ' ' || *c == '\t' || *c == '\r' || *c == '\n' || (c[0] == '\\' && (c[1] == '\n' || c[1] == '\r'))) c++;
		if (!*c) break;
		size_t len = 0;
		while (*c && *c != ' ' && *c != '\t' && *c != '\r' && *c != '\n')
		{
			if (c[0] == '\\' && c[1] == ' ') c++;
			else if (c[0] == '$' && c[1] == '$') c++;
			else if (c[0] == '\\' && (c[1] == '\n' || c[1] == '\r')) break;
			if (len + 1 >= sizeof(path)) goto DONE;
			path[len++] = *c++;
		}
		path[len] = 0;
		int64_t mtime = cc_cache_mtime_ms(path);
		if (mtime < 0 || mtime >= stamp) goto DONE;
		files++;
	}
	// The source is always listed, so an empty list means the file is malformed.
	older = files > 0;
DONE:
	free(text);
	return older;
}

// Computes the cache `key` for `cmd` and `version`. If a fresh cached object exists, copies it to
// `out_name` and returns true.
bool cc_cache_fetch(const char *cmd, const char *version, const char *out_name, char key[65])
{
	const void *parts[4] = { CC_CACHE_FORMAT, version, cc_cache_cwd, cmd };
	size_t lens[4];
	for (int i = 0; i < 4; i++) lens[i] = strlen(parts[i]) + 1;
	sha256_parts_hex(parts, lens, 4, key);
	char obj[PATH_MAX];
	char dep[PATH_MAX];
	cc_cache_path(obj, sizeof(obj), key, ".o");
	cc_cache_path(dep, sizeof(dep), key, ".d");
	int64_t stamp = cc_cache_mtime_ms(obj);
	bool hit = stamp >= 0 && cc_cache_deps_older(dep, stamp) && cc_cache_copy(obj, out_name);
	__atomic_fetch_add(hit ? &compiler.stats.cache_hits : &compiler.stats.cache_misses, 1, __ATOMIC_RELAXED);
	return hit;
}

// Writes a temporary depfile path for `key` into `out`, unique per process and `out` buffer so
// concurrent compiles of the same command don't collide.
void cc_cache_dep_temp(const char *key, char *out, size_t size)
{
	char suffix[64];
	snprintf(suffix, sizeof(suffix), ".%ld.%p.d", (long)getpid(), (void *)out);
	cc_cache_path(out, size, key, suffix);
}

// Stores `dep_temp` as <key>.d and copies `out_name` to <key>.o with mtime `started` (compile
// start time in ms), so any input modified during the compile is not older than the object.
void cc_cache_store(const char *key, const char *out_name, const char *dep_temp, int64_t started)
{
	char obj[PATH_MAX];
	char dep[PATH_MAX];
	char temp[PATH_MAX];
	cc_cache_path(obj, sizeof(obj), key, ".o");
	cc_cache_path(dep, sizeof(dep), key, ".d");
	snprintf(temp, sizeof(temp), "%s.o", dep_temp);
	// Rename <key>.d before <key>.o so a new object is never paired with an old depfile.
	if (rename(dep_temp, dep) != 0
		|| !cc_cache_copy(out_name, temp)
		|| !cc_cache_set_mtime_ms(temp, started)
		|| rename(temp, obj) != 0)
	{
		unlink(dep_temp);
		unlink(temp);
	}
}
