#include <stdio.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <limits.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>

struct FileInfo{
    char name[256];
    time_t mtime;
    blkcnt_t blocks;
    mode_t mode;
    uid_t uid;   // 文件所有者的用户 ID
    gid_t gid;   // 文件所属组的组 ID
    off_t size;  // 文件大小
};

const char *get_color(mode_t mode){
    if(S_ISDIR(mode)){
        return "\033[34m";
    }

    if (S_ISLNK(mode)) {
        return "\033[36m";
    }

    if (mode & (S_IXUSR | S_IXGRP | S_IXOTH)) {
        return "\033[32m";
    }

    return "\033[0m";
}

int compare_mtime_desc(const void *a,const void *b){
    const struct FileInfo *file_a = a;
    const struct FileInfo *file_b = b;
    
    if(file_a->mtime > file_b->mtime){
        return -1;
    }
    if(file_a->mtime < file_b->mtime){    //比较函数
        return 1;
    }
    return 0;
}

void reverse_files(struct FileInfo *files, size_t count)
{
    for (size_t i = 0; i < count / 2; i++) {
        struct FileInfo temp = files[i];

        files[i] = files[count - 1 - i];

        files[count - 1 - i] = temp;
    }
}

char get_file_type(mode_t mode)
{
    if (S_ISREG(mode)) return '-';
    if (S_ISDIR(mode)) return 'd';
    if (S_ISLNK(mode)) return 'l';
    if (S_ISCHR(mode)) return 'c';
    if (S_ISBLK(mode)) return 'b';
    if (S_ISFIFO(mode)) return 'p';
    if (S_ISSOCK(mode)) return 's';

    return '?';
}

void get_permissions(mode_t mode, char permissions[])
{
    permissions[0] = (mode & S_IRUSR) ? 'r' : '-';
    permissions[1] = (mode & S_IWUSR) ? 'w' : '-';
    permissions[2] = (mode & S_IXUSR) ? 'x' : '-';

    permissions[3] = (mode & S_IRGRP) ? 'r' : '-';
    permissions[4] = (mode & S_IWGRP) ? 'w' : '-';
    permissions[5] = (mode & S_IXGRP) ? 'x' : '-';

    permissions[6] = (mode & S_IROTH) ? 'r' : '-';
    permissions[7] = (mode & S_IWOTH) ? 'w' : '-';
    permissions[8] = (mode & S_IXOTH) ? 'x' : '-';

    permissions[9] = '\0';
}

void get_mode_string(mode_t mode, char result[])
{
    result[0] = get_file_type(mode);

    get_permissions(mode, result + 1);
}

void print_inode_entry(const char *full_path,const char *name){
    struct stat st;

    if(lstat(full_path,&st) == -1){   //获取文件属性
        perror(full_path);
        return;
    }

    printf("%lu %s%s\033[0m\n",(unsigned long)st.st_ino,get_color(st.st_mode),name);
}

void print_long_entry(const char *full_path,const char *name,int show_inode,int username_width,int group_width,int size_width){
    struct stat st;
    if(lstat(full_path,&st) == -1){
        perror(full_path);
        return;
    }     //错误处理

    //下面六行在做一件事 获取和处理用户名和组名
    char mode_string[11];
    get_mode_string(st.st_mode,mode_string);

    struct passwd *pw = getpwuid(st.st_uid);
    struct group *gr = getgrgid(st.st_gid);

    const char *username = pw ? pw->pw_name : "?";
    const char *groupname = gr ? gr->gr_name : "?";

    char time_string[64];

    struct tm *tm_info = localtime(&st.st_mtime);

    if(tm_info == NULL){
        snprintf(time_string, sizeof(time_string), "???");
    }
    else{
        strftime(time_string, sizeof(time_string), "%b %e %H:%M", tm_info);
    }

    if(show_inode){
        printf("%lu ",(unsigned long)st.st_ino);
    }
    printf("%s %2lu %-*s %-*s %*ld %s %s%s\033[0m\n",mode_string,(unsigned long)st.st_nlink,username_width,username,group_width,groupname,size_width,(long)st.st_size,time_string,get_color(st.st_mode),name);
}

void list_directory(const char *path,int show_all,int show_long,int show_inode,int show_time,int reverse,int show_recursive,int show_size){
    struct stat st;

    if(stat(path,&st) == -1){
        perror(path);
        return;
    }

    // if(S_ISREG(st.st_mode)){
    //     printf("%s\n",path);
    //     return;
    // }
    if(S_ISREG(st.st_mode)){
        if(show_size){
            printf("%ld ",(long)st.st_blocks);
        }

        if(show_long){
            print_long_entry(path, path,show_inode,0,0,0);
        }
        else if(show_inode){
            print_inode_entry(path,path);
        }
        else{
            printf("%s\n",path);
        }
        return;
    }

    if(!S_ISDIR(st.st_mode)){
        if(show_size){
            printf("%ld ",(long)st.st_blocks);
        }
        if(show_long){
            print_long_entry(path,path,show_inode,0,0,0);
        }
        else if(show_inode){
            print_inode_entry(path,path);
        }
        else{
            printf("%s\n",path);
        }
        return;
    }

    DIR *dir = opendir(path);
    struct FileInfo *files = NULL;
    size_t count = 0;
    size_t capacity = 0;

    if(dir == NULL){
        perror(path);
        return;
    }

    struct dirent *entry;

    while((entry = readdir(dir)) != NULL){
        if(!show_all && entry->d_name[0] == '.'){
            continue;
        }

        if(count == capacity){
            size_t new_capacity;
            if(capacity == 0){
                new_capacity = 16;
            }
            else{
                new_capacity = capacity * 2;
            }

            struct FileInfo *temp = realloc(files,new_capacity * sizeof(struct FileInfo));
            
            if(temp == NULL){
                perror("realloc");
                free(files);
                closedir(dir);
                return;
            }
            files = temp;
            capacity = new_capacity;
        }

        char full_path[PATH_MAX];
        int ret = snprintf(full_path,sizeof(full_path),"%s/%s",path,entry->d_name);
        if(ret < 0 || (size_t)ret >= sizeof(full_path)){
            fprintf(stderr,"路径过长：%s/%s\n",path,entry->d_name);
            continue;
        }

        struct stat file_st;
        if(lstat(full_path,&file_st) == -1){
            perror(full_path);
            continue;
        }
        snprintf(files[count].name,sizeof(files[count].name),"%s",entry->d_name);
        files[count].mtime = file_st.st_mtime;
        files[count].blocks = file_st.st_blocks;
        files[count].mode = file_st.st_mode;
        files[count].uid = file_st.st_uid;
        files[count].gid = file_st.st_gid;
        files[count].size = file_st.st_size;

        count++;
    }

    closedir(dir);
    if(show_time && count > 1){
        qsort(files,count,sizeof(struct FileInfo),compare_mtime_desc);
    }
    if(reverse){
        reverse_files(files,count);
    }

    int username_width = 0;

    for(size_t i = 0; i < count; i++){
        struct passwd *pw = getpwuid(files[i].uid);

        const char *username = pw ? pw->pw_name : "?";

        int len = (int)strlen(username);

        if(len > username_width){
            username_width = len;
        }
    }
    int group_width = 0;

    for(size_t i = 0; i < count; i++){
        struct group *gr = getgrgid(files[i].gid);
        const char *groupname = gr ? gr->gr_name : "?";

        int len = (int)strlen(groupname);

        if(len > group_width){
            group_width = len;
        }
    }

    int size_width = 0;

    for(size_t i = 0; i < count; i++){
        char size_string[32];

        snprintf(size_string, sizeof(size_string),
                "%ld", (long)files[i].size);

        int len = (int)strlen(size_string);

        if(len > size_width){
            size_width = len;
        }
    }

    for(size_t i=0;i < count;i++){
        char full_path[PATH_MAX];
        int ret = snprintf(full_path,sizeof(full_path),"%s/%s",path,files[i].name);
        if(ret < 0 || (size_t)ret >= sizeof(full_path)){
            fprintf(stderr,"路径过长：%s/%s\n",path,files[i].name);
            continue;
        }

        if(show_size){
            printf("%ld ",(long)files[i].blocks);
        }

        if(show_long){
            print_long_entry(full_path,files[i].name,show_inode,username_width,group_width,size_width);
        }
        else if(show_inode){
            print_inode_entry(full_path,files[i].name);
        }
        else{
            printf("%s%s\033[0m\n",get_color(files[i].mode),files[i].name);
        }
    }
    if(show_recursive){
        for(size_t i = 0;i < count;i++){
            if(strcmp(files[i].name,".") == 0 || strcmp(files[i].name,"..") == 0){
                continue;
            }

            char sub_path[PATH_MAX]; //拼接路径
            int ret = snprintf(sub_path,sizeof(sub_path),"%s/%s",path,files[i].name);
            if (ret < 0 || (size_t)ret >= sizeof(sub_path)) {
                fprintf(stderr, "路径过长：%s/%s\n",path, files[i].name);
                continue;
            }

            struct  stat st;
            if(lstat(sub_path,&st) == -1){
                perror(sub_path);
                continue;
            }
            if(S_ISDIR(st.st_mode)){
                printf("\n%s:\n",sub_path);
                list_directory(sub_path,show_all,show_long,show_inode,show_time,reverse,show_recursive,show_size);
            }
            
        }
    }
    free(files);
    files = NULL;
}

int main(int argc,char *argv[]){
    // const char *path = ".";
    
    // if(argc > 1){
    //     path = argv[1];
    // }

    // list_directory(path);
    int show_all = 0;
    int opt;
    int show_long = 0;
    int show_inode = 0;
    int show_time = 0;
    int reverse = 0;
    int show_recursive = 0;
    int show_size = 0;

    opterr = 0;

    while((opt = getopt(argc,argv,"alRtris")) != -1){
        switch(opt){
            case 'a':
                show_all = 1;
                break;
            case 'l':
                show_long = 1;
                break;
            case 'R':
                show_recursive = 1;
                break;
            case 't':
                show_time = 1;
                break;
            case 'r':
                reverse = 1;
                break;
            case 'i':
                show_inode = 1;
                break;
            case 's':
                show_size = 1;
                break;
            case '?':
                fprintf(stderr,"no recognize -%c\n",optopt);
                return 1;
        }
    }

    if(optind == argc){
        list_directory(".",show_all,show_long,show_inode,show_time,reverse,show_recursive,show_size);
    }
    else{
        // for(int i = 1;i < argc;i++){
        //     printf("%s:\n",argv[i]);
        //     list_directory(argv[i]);
        //     printf("\n");
        // }
        for(int i=optind;i < argc;i++){

            struct stat st;

            if(argc - optind > 1 && stat(argv[i],&st) == 0 && S_ISDIR(st.st_mode)){
                if(i > optind){
                    printf("\n");
                }
                printf("%s:\n",argv[i]);
            }
            list_directory(argv[i],show_all,show_long,show_inode,show_time,reverse,show_recursive,show_size);
        }
    }

    // printf("%s目录颜色测试\033[0m\n", get_color(S_IFDIR));
    // printf("%s可执行文件颜色测试\033[0m\n", get_color(S_IFREG | S_IXUSR));  
    // printf("%s符号链接颜色测试\033[0m\n", get_color(S_IFLNK));
    // printf("%s普通文件颜色测试\033[0m\n", get_color(S_IFREG));
    
    return 0;
}



























