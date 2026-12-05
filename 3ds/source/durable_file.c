#include "durable_file.h"
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <unistd.h>
#include <errno.h>

#define DURABLE_MAGIC 0x47494f44u /* DOIG */
#define DELETE_MAGIC 0x44494f44u /* DOID */
typedef struct {
	uint32_t magic,version;
	uint64_t generation;
	uint32_t size,sum,reserved,header_sum;
} Generation;
_Static_assert(sizeof(Generation)==32,"Stable generation header");
static bool recovered;

static uint32_t hash_more(uint32_t hash,const void *data,size_t size)
{
	const uint8_t *p=data;
	for(size_t i=0;i<size;i++)hash=(hash^p[i])*16777619u;
	return hash;
}
static uint32_t hash(const void *data,size_t size){return hash_more(2166136261u,data,size);}
static bool named(char out[256],const char *path,const char *suffix)
{
	const int n=snprintf(out,256,"%s%s",path,suffix);
	return n>=0 && n<256;
}
static bool present(const char *path)
{
	FILE *f=fopen(path,"rb");if(!f)return false;fclose(f);return true;
}
static bool deleted(const char *path)
{
	/* This name is installed only after the staging marker is closed and
	   verified. Never truncate it: even damage to a consumed marker must
	   not resurrect an already consumed run from an old generation. */
	char name[256];return !named(name,path,".deleted") || present(name);
}
static bool close_written(FILE *f)
{
	bool ok=fflush(f)==0;
	/* Some devoptabs do not implement fsync. fclose still commits their
	   handle; failures from implementations that do support it are fatal. */
	if(ok && fsync(fileno(f))!=0 && errno!=ENOSYS && errno!=EINVAL && errno!=ENOTSUP)ok=false;
	return fclose(f)==0 && ok;
}
static bool body_hash(FILE *f,uint32_t size,uint32_t expected)
{
	uint8_t block[1024];uint32_t sum=2166136261u;
	while(size){
		size_t n=size>sizeof block?sizeof block:size;
		if(fread(block,1,n,f)!=n)return false;
		sum=hash_more(sum,block,n);size-=(uint32_t)n;
	}
	return sum==expected && fgetc(f)==EOF && !ferror(f);
}
static bool inspect(const char *path,Generation *g)
{
	FILE *f=fopen(path,"rb");if(!f)return false;
	bool ok=fread(g,1,sizeof *g,f)==sizeof *g && g->magic==DURABLE_MAGIC && g->version==1 &&
	    g->generation && !g->reserved && g->size<=1024u*1024u &&
	    g->header_sum==hash(g,offsetof(Generation,header_sum));
	if(ok)ok=body_hash(f,g->size,g->sum);
	fclose(f);return ok;
}
static bool matches(const char *path,const void *data,size_t size)
{
	FILE *f=fopen(path,"rb");if(!f)return false;
	bool ok=body_hash(f,(uint32_t)size,hash(data,size));fclose(f);return ok;
}
static bool raw_read(const char *path,void *data,size_t capacity,size_t *size,DurableValidator valid,void *context)
{
	FILE *f=fopen(path,"rb");if(!f)return false;
	*size=fread(data,1,capacity,f);
	bool ok=fgetc(f)==EOF && !ferror(f);fclose(f);
	return ok && (!valid || valid(data,*size,context));
}
bool durable_read(const char *path,void *data,size_t capacity,size_t *size,DurableValidator valid,void *context)
{
	recovered=false;
	if(!path || !data || !size || deleted(path))return false;
	char names[2][256];Generation g[2];bool ok[2];
	if(!named(names[0],path,".gen0") || !named(names[1],path,".gen1"))return false;
	for(int i=0;i<2;i++)ok[i]=inspect(names[i],&g[i]) && g[i].size<=capacity;
	for(int attempt=0;attempt<2;attempt++){
		int i=ok[0] && (!ok[1] || g[0].generation>=g[1].generation)?0:ok[1]?1:-1;
		if(i<0)break;
		ok[i]=false;FILE *f=fopen(names[i],"rb");if(!f)continue;
		bool read=fseek(f,sizeof(Generation),SEEK_SET)==0 && fread(data,1,g[i].size,f)==g[i].size;
		fclose(f);
		if(read && (!valid || valid(data,g[i].size,context))){
			*size=g[i].size;recovered=!matches(path,data,*size);return true;
		}
	}
	/* A checked raw pending mirror can outlive a failed replacing rename.
	   The previous release used .tmp for its interrupted writes. */
	const char *suffix[]={".pending",".tmp"};
	for(unsigned i=0;i<sizeof suffix/sizeof *suffix;i++){
		char old[256];
		if(named(old,path,suffix[i]) && raw_read(old,data,capacity,size,valid,context)){recovered=true;return true;}
	}
	return raw_read(path,data,capacity,size,valid,context);
}
bool durable_write(const char *path,const void *data,size_t size,DurableValidator valid,void *context)
{
	if(!path || !data || size>1024u*1024u || (valid && !valid(data,size,context)))return false;
	char name[2][256],pending[256],tombstone[256];Generation g[2];bool ok[2];
	if(!named(name[0],path,".gen0") || !named(name[1],path,".gen1") ||
	   !named(pending,path,".pending") || !named(tombstone,path,".deleted"))return false;
	for(int i=0;i<2;i++)ok[i]=inspect(name[i],&g[i]);
	int current=ok[0] && (!ok[1] || g[0].generation>=g[1].generation)?0:ok[1]?1:-1;
	uint64_t generation=current<0?1:g[current].generation+1;
	if(!generation)return false;
	const int slot=current<0?0:1-current;
	Generation next={DURABLE_MAGIC,1,generation,(uint32_t)size,hash(data,size),0,0};
	next.header_sum=hash(&next,offsetof(Generation,header_sum));
	FILE *f=fopen(name[slot],"wb");if(!f)return false;
	bool wrote=fwrite(&next,1,sizeof next,f)==sizeof next && fwrite(data,1,size,f)==size;
	if(!close_written(f) || !wrote)return false;
	Generation checked;if(!inspect(name[slot],&checked))return false;
	/* A new generation is the commit. The canonical file is only a mirror;
	   libctru may delete it before a failing rename, but journals survive. */
	f=fopen(pending,"wb");
	if(f){
		wrote=fwrite(data,1,size,f)==size;
		if(close_written(f) && wrote && matches(pending,data,size))rename(pending,path);
	}
	/* Do not allow old consumed generations to reappear before this new
	   generation has been fully verified. */
	if(present(tombstone) && remove(tombstone)!=0)return false;
	return true;
}
bool durable_remove(const char *path)
{
	if(!path)return false;
	char tombstone[256],pending[256];
	if(!named(tombstone,path,".deleted") || !named(pending,path,".delete-pending"))return false;
	if(deleted(path))return true;
	FILE *f=fopen(pending,"wb");if(!f)return false;
	uint32_t marker[4]={DELETE_MAGIC,1,~DELETE_MAGIC,0};
	marker[3]=hash(marker,3*sizeof marker[0]);
	bool wrote=fwrite(marker,1,sizeof marker,f)==sizeof marker;
	if(!close_written(f) || !wrote)return false;
	if(!matches(pending,marker,sizeof marker) || rename(pending,tombstone)!=0)return false;
	const char *suffix[]={"",".gen0",".gen1",".pending",".tmp",".delete-pending"};
	for(unsigned i=0;i<sizeof suffix/sizeof *suffix;i++){
		char name[256];if(named(name,path,suffix[i]))remove(name);
	}
	return true;
}
bool durable_exists(const char *path)
{
	if(!path || deleted(path))return false;
	if(present(path))return true;
	char name[256];Generation g;
	return (named(name,path,".gen0") && inspect(name,&g)) ||
	    (named(name,path,".gen1") && inspect(name,&g)) ||
	    (named(name,path,".pending") && present(name)) ||
	    (named(name,path,".tmp") && present(name));
}
bool durable_last_recovered(void){return recovered;}
