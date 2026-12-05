#ifndef DOI_RAW_FILE_FIXTURE_H
#define DOI_RAW_FILE_FIXTURE_H
/* Existing corruption/migration cases explicitly supply a raw legacy file
   with no recovery generations. Recovery itself is tested separately. The
   application's separately compiled persistence functions are unaffected. */
#include <stdio.h>
#include <string.h>
#include "durable_file.h"
static inline void fixture_damage_mirror(const char *path)
{
	FILE *f=fopen(path,"wb");
	if(f){fputs("bad",f);fclose(f);}
}
static inline void fixture_clear_generations(const char *path)
{
	const char *suffix[]={".gen0",".gen1",".pending",".tmp",".deleted",".delete-pending"};
	for(unsigned i=0;i<sizeof suffix/sizeof *suffix;i++){
		char name[320];int n=snprintf(name,sizeof name,"%s%s",path,suffix[i]);
		if(n>=0 && n<(int)sizeof name)remove(name);
	}
}
static inline FILE *fixture_raw_open(const char *path,const char *mode)
{
	if(strchr(mode,'w') || strchr(mode,'a') || strchr(mode,'+'))fixture_clear_generations(path);
	return fopen(path,mode);
}
static inline int fixture_remove(const char *path)
{
	fixture_clear_generations(path);return remove(path);
}
#define fopen fixture_raw_open
#define remove fixture_remove
#endif
