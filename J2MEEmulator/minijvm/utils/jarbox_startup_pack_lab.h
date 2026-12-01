/* Desktop-only experiment: persist validated raw immutable entry bytes,
 * not converted bytecode, executable state, or pointer-bearing metadata.
 * Included after the native classpath cache definitions.
 * Local identity binds the pack to the original on-disk archive. Each
 * restored entry must match exact archive name, length and source CRC.
 * CRC is for accidental corruption, not authentication. Do not enable
 * in production until private storage, strong identity, lifecycle and
 * per-JAR deletion contracts have been implemented and tested. */
#ifndef JARBOX_STARTUP_PACK_LAB_H
#define JARBOX_STARTUP_PACK_LAB_H
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>

#define JB_PACK_HEADER 68u
#define JB_PACK_MAX (JARBOX_CLASSPATH_DATA_BUDGET + JB_PACK_HEADER)
static const unsigned char jb_pack_magic[8]={'J','B','R','A','W','P','0','1'};
static void jb_pack_put(unsigned char *p, uint64_t x, unsigned n) {
    for(unsigned i=0;i<n;i++)p[i]=(unsigned char)(x>>(8*i));
}
static uint64_t jb_pack_get(const unsigned char *p,unsigned n) {
    uint64_t x=0;for(unsigned i=0;i<n;i++)x|=(uint64_t)p[i]<<(8*i);return x;
}
static void jb_pack_identity(unsigned char *p,const struct stat *s) {
    uint64_t fields[]={s->st_dev,s->st_ino,s->st_size,s->st_mtime,s->st_ctime,
#if defined(__APPLE__)
      s->st_mtimespec.tv_nsec,s->st_ctimespec.tv_nsec
#else
      s->st_mtim.tv_nsec,s->st_ctim.tv_nsec
#endif
    };
    for(unsigned i=0;i<7;i++)jb_pack_put(p+8*i,fields[i],8);
}
static int jb_pack_same_identity(const unsigned char *p,const struct stat *s) {
    unsigned char identity[56];jb_pack_identity(identity,s);
    return !memcmp(p,identity,sizeof identity);
}
static int jb_pack_atomic_write(const char *path,const unsigned char *data,size_t n) {
    size_t len=strlen(path);
    if(!len||len>4000)return 0;
    char tmp[4096];snprintf(tmp,sizeof tmp,"%s.tmp.XXXXXX",path);
    int fd=mkstemp(tmp);if(fd<0)return 0;
    FILE *f=fdopen(fd,"wb");
    int ok=0;
    if(f) {
        ok=fwrite(data,1,n,f)==n && fflush(f)==0 && fsync(fd)==0;
        if(fclose(f))ok=0;
    } else close(fd);
    if(ok)ok=rename(tmp,path)==0;
    if(!ok)unlink(tmp);
    return ok;
}
int zip_classpath_cache_pack_save(const char *jarpath,const char *packpath) {
    if(!jarpath||!packpath||!strcmp(jarpath,packpath))return -1;
    unsigned char *data=malloc(JB_PACK_MAX);
    if(!data)return -1;
    size_t used=JB_PACK_HEADER;unsigned count=0;
    struct stat before,after,dest;
    if(stat(jarpath,&before)||!S_ISREG(before.st_mode)||
       (!stat(packpath,&dest)&&dest.st_dev==before.st_dev&&dest.st_ino==before.st_ino))goto failed;
    memcpy(data,jb_pack_magic,8);jb_pack_identity(data+8,&before);
    if(pthread_mutex_trylock(&jarbox_classpath_lock))goto failed;
    jarbox_classpath_trim_locked();
    JarBoxClasspathReader *reader=NULL;
    for(unsigned i=0;i<JARBOX_CLASSPATH_CACHE_SLOTS;i++){
        JarBoxClasspathReader *r=&jarbox_classpath_cache[i];
        if(r->path&&!strcmp(r->path,jarpath)&&jarbox_classpath_same_file(&r->identity,&before)){reader=r;break;}
    }
    if(reader)for(unsigned i=0;i<JARBOX_CLASSPATH_DATA_BUCKETS;i++){
        for(JarBoxClasspathData *e=reader->data[i];e;e=e->next){
            size_t cost=8+e->name_bytes+e->size;
            if(cost>JB_PACK_MAX-used||count>=JARBOX_CLASSPATH_DATA_MAX_COUNT)continue;
            jb_pack_put(data+used,e->name_bytes,4);jb_pack_put(data+used+4,e->size,4);
            memcpy(data+used+8,e->payload,e->name_bytes+e->size);
            used+=cost;++count;
        }
    }
    jarbox_classpath_trim_locked();
    pthread_mutex_unlock(&jarbox_classpath_lock);
    if(!count||stat(jarpath,&after)||!jarbox_classpath_same_file(&before,&after))goto failed;
    jb_pack_put(data+64,count,4);
    if(!jb_pack_atomic_write(packpath,data,used))goto failed;
    free(data);return (int)count;
failed:free(data);return -1;
}
static unsigned char *jb_pack_read(const char *path,size_t *size) {
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return NULL;
    struct stat s,after;
    if(fstat(fd,&s)||!S_ISREG(s.st_mode)||s.st_size<JB_PACK_HEADER||
       (uint64_t)s.st_size>JB_PACK_MAX){close(fd);return NULL;}
    FILE *f=fdopen(fd,"rb");if(!f){close(fd);return NULL;}
    size_t n=(size_t)s.st_size;
    unsigned char *data=malloc(n);
    int ok=data&&fread(data,1,n,f)==n&&fgetc(f)==EOF&&!ferror(f)&&
        !fstat(fd,&after)&&jarbox_classpath_same_file(&s,&after);
    fclose(f);if(!ok){free(data);return NULL;}*size=n;return data;
}
int zip_classpath_cache_pack_load(const char *jarpath,const char *packpath) {
    if(!jarpath||!packpath||!strcmp(jarpath,packpath))return -1;
    size_t size=0,pos=JB_PACK_HEADER;
    unsigned char *data=jb_pack_read(packpath,&size);
    if(!data)return -1;
    struct stat before,after;
    JarBoxClasspathReader fresh={0};
    unsigned count=(unsigned)jb_pack_get(data+64,4);
    int result=-1,opened=0;
    unsigned char *seen=NULL;
    if(memcmp(data,jb_pack_magic,8)||!count||count>JARBOX_CLASSPATH_DATA_MAX_COUNT||
       stat(jarpath,&before)||!S_ISREG(before.st_mode)||before.st_size<=0||
       before.st_size>JARBOX_CLASSPATH_CACHE_MAX_BYTES||!jb_pack_same_identity(data+8,&before))goto end;
    if(!mz_zip_reader_init_file(&fresh.archive,jarpath,MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY))goto end;
    opened=1;
    unsigned entries=mz_zip_reader_get_num_files(&fresh.archive);
    if(!entries||entries>20000)goto end;
    seen=calloc(entries,1);
    if(!seen)goto end;
    jarbox_name_index_build(&fresh.names,&fresh.archive);
    /* Validate entire pack before publishing any cache bytes. */
    for(unsigned i=0;i<count;i++){
        if(size-pos<8)goto end;
        size_t name=(size_t)jb_pack_get(data+pos,4),len=(size_t)jb_pack_get(data+pos+4,4);
        pos+=8;
        if(name<2||name>1024||!len||len>JARBOX_CLASSPATH_DATA_MAX_ENTRY||
           name>size-pos||len>size-pos-name)goto end;
        const char *entry=(const char *)(data+pos);
        if(entry[name-1]||memchr(entry,0,name-1))goto end;
        int index=jarbox_name_index_find(&fresh.names,entry);
        if(index==-2)index=mz_zip_reader_locate_file(&fresh.archive,entry,NULL,MZ_ZIP_FLAG_CASE_SENSITIVE);
        mz_zip_archive_file_stat info={0};
        if(index<0||(unsigned)index>=entries||seen[index]||
           !mz_zip_reader_file_stat(&fresh.archive,(mz_uint)index,&info)||
           info.m_uncomp_size!=len||mz_crc32(MZ_CRC32_INIT,data+pos+name,len)!=info.m_crc32)goto end;
        seen[index]=1;
        pos+=name+len;
    }
    if(pos!=size||stat(jarpath,&after)||!jarbox_classpath_same_file(&before,&after))goto end;
    fresh.path=strdup(jarpath);if(!fresh.path)goto end;
    fresh.identity=before;
    if(pthread_mutex_trylock(&jarbox_classpath_lock))goto end;
    jarbox_classpath_trim_locked();
    if(!stat(jarpath,&after)&&jarbox_classpath_same_file(&before,&after)){
        JarBoxClasspathReader *reader=NULL;
        for(unsigned i=0;i<JARBOX_CLASSPATH_CACHE_SLOTS;i++){
            JarBoxClasspathReader *r=&jarbox_classpath_cache[i];
            if(r->path&&!strcmp(r->path,jarpath)){reader=r;break;}
        }
        if(!reader)reader=jarbox_classpath_victim();
        if(!reader->path||strcmp(reader->path,jarpath)||!jarbox_classpath_same_file(&reader->identity,&before)){
            jarbox_classpath_close(reader);
            *reader=fresh;
            // miniz file callback context points to its owning archive.
            reader->archive.m_pIO_opaque=&reader->archive;
            memset(&fresh,0,sizeof fresh);opened=0;
        }
        pos=JB_PACK_HEADER;result=0;
        for(unsigned i=0;i<count;i++){
            size_t name=(size_t)jb_pack_get(data+pos,4),len=(size_t)jb_pack_get(data+pos+4,4);
            pos+=8;
            const char *entry=(const char *)(data+pos);
            if(!jarbox_classpath_data_find(reader,entry)){
                ByteBuf buf={0};buf.buf=(c8 *)(data+pos+name);buf.wp=(u32)len;buf._alloc_size=(u32)len;
                jarbox_classpath_data_add(reader,entry,&buf);
                if(jarbox_classpath_data_find(reader,entry))++result;
            }
            pos+=name+len;
        }
        jarbox_classpath_touch(reader);
        if(stat(jarpath,&after)||!jarbox_classpath_same_file(&before,&after)){
            jarbox_classpath_close(reader);result=-1;
        }
    }
    jarbox_classpath_trim_locked();
    pthread_mutex_unlock(&jarbox_classpath_lock);
end:
    free(seen);jarbox_name_index_clear(&fresh.names);
    if(opened)mz_zip_reader_end(&fresh.archive);
    free(fresh.path);free(data);return result;
}
#endif
