#ifndef _FILE_ENUMERATOR_H
#define _FILE_ENUMERATOR_H

#include <stdbool.h>

typedef struct file_enumerator_s file_enumerator_t;

file_enumerator_t* file_enumerator_start(const char* pattern, const char* path, unsigned depth, file_enumerator_t** storage); 
bool file_enumerator_available(file_enumerator_t* ffe);
const char* file_enumerator_get(file_enumerator_t* ffe);
const char* file_enumerator_next(file_enumerator_t* ffe);
void file_enumerator_terminate(file_enumerator_t* ffe);

#endif // _FILE_ENUMERATOR_H
