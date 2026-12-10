#include <unistd.h>
#include <stdio.h>
#include <dirent.h>
#include <string.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <stdbool.h>
#include <linux/limits.h>
#include <regex.h>
#include "file_enumerator.h"

typedef struct ff_iter_s ff_iter_t;
struct ff_iter_s {
    volatile    ff_iter_t*  prev;
    size_t      zap_index;
    size_t      restore_index;
    DIR*        dp;
};

struct file_enumerator_s {
    file_enumerator_t**    storage;
    char                path[PATH_MAX];
    volatile ff_iter_t* ffi;
    unsigned            max_depth;
    unsigned            depth;
    regex_t             regex;
    regmatch_t          regmatch[1];
};

static bool ff_enter(file_enumerator_t* ffe) {
    if (NULL == ffe 
            || (ffe->max_depth && ffe->depth >= ffe->max_depth)) {
        return false;
    }
    ff_iter_t* ffi = calloc(1, sizeof(*ffi));
    if (ffi) {
        ffi->dp = opendir(ffe->path);
        if (NULL == ffi->dp) {
            fprintf(stderr,"cannot open directory: %s\n", ffe->path);
            free(ffi);
            return false;
        }
        ffi->restore_index = strlen(ffe->path);
        ffe->path[ffi->restore_index] = '/';
        ffe->path[ffi->restore_index+1] = '\0';
        ffi->zap_index = strlen(ffe->path);
        ffi->prev = ffe->ffi;
        ffe->ffi = ffi;
        ++ffe->depth;
    }
    return true;
}

static void ff_leave(file_enumerator_t* ffe) {
    if (ffe && ffe->ffi) {
        // typecast to remove warning due to volatile qualifier
        ff_iter_t* ffi = (ff_iter_t*)ffe->ffi;
        closedir(ffi->dp);
        ffe->path[ffi->restore_index] = '\0';
        ffe->ffi = ffi->prev;
        free(ffi);
        --ffe->depth;
        if (ffe->ffi == NULL) {
            regfree(&ffe->regex);
            ffe->storage = NULL;
            free(ffe);
        }
    }
}

const char* file_enumerator_next(file_enumerator_t* ffe) {
    if (NULL == ffe) {
        return NULL;
    }
    while(ffe->ffi) {
        struct dirent *entry;
        struct stat statbuf;
        while((entry = readdir(ffe->ffi->dp)) != NULL) {
            ffe->path[ffe->ffi->zap_index] = 0;
            strcat(ffe->path, entry->d_name);
            lstat(ffe->path,&statbuf);
            if(S_ISDIR(statbuf.st_mode)) {
                /* Found a directory, but ignore . and .. */
                if(strcmp(".",entry->d_name) == 0 ||
                    strcmp("..",entry->d_name) == 0)
                    continue;
                /* Recurse */
                ff_enter(ffe);
            }
            else if (0 == regexec(&ffe->regex, entry->d_name, 1, ffe->regmatch, 0)) {
                return ffe->path;
            }
        }
        ff_leave(ffe);
    }
    return NULL;
}

bool file_enumerator_available(file_enumerator_t* ffe) {
    if (ffe) {
        return ffe->ffi != NULL;
    }
    return false;
}

const char* file_enumerator_get(file_enumerator_t* ffe) {
    if (ffe && ffe->ffi) {
        return ffe->path;
    }
    return NULL;
}

file_enumerator_t* file_enumerator_start(const char* pattern, const char* path, unsigned depth, file_enumerator_t** storage) {
    file_enumerator_t* ffe = calloc(1, sizeof(*ffe));
    if (ffe) {
        if (0 == regcomp(&ffe->regex, pattern, REG_EXTENDED)) {
            ffe->max_depth = depth;
            strcpy(ffe->path, path);
            ffe->ffi = NULL;
            if (ff_enter(ffe)) {
                file_enumerator_next(ffe);
                ffe->storage = storage;
                return ffe;
            } else {
                regfree(&ffe->regex);
            }
        } else {
            fprintf(stderr, "%s is an invalid regular expression\n", pattern);
        }
        free(ffe);
        ffe = NULL;
    }
    return ffe;
}

void file_enumerator_terminate(file_enumerator_t* ffe) {
    while(ffe->ffi) {
        ff_leave(ffe);
    }
}
