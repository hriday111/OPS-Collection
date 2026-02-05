#define _XOPEN_SOURCE 700
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>
#define ERR(source) (perror(source), fprintf(stderr, "%s:%d\n", __FILE__, __LINE__), exit(EXIT_FAILURE))

static int index_dirfd = -1;


int walk(const char* fpath, const struct stat *statptr, int fileflags, struct FTW *ftw_buf)
{
    (void)statptr;
    if(fileflags!=FTW_F){return 0;}
    const char* filename = fpath + ftw_buf->base;
    char target[4096];
    snprintf(target, sizeof(target), "../../%s", fpath);
    if (symlinkat(target, index_dirfd, filename) == -1) {
        if (errno == EEXIST) {
            fprintf(stderr, "Duplicate title: %s\n", filename);
        } else {
            ERR("symlinkat");
        }
        return -1;  // abort nftw
    }

    return 0;
}

void build_by_visible_title_index()
{
    if (mkdir("index", 0755) == -1) {
        perror("mkdir index");
        exit(EXIT_FAILURE);
    }

    if (mkdir("index/by-visible-title", 0755) == -1) {
        perror("mkdir index/by-visible-title");
        exit(EXIT_FAILURE);
    }
    if (mkdir("index/by-title", 0755) == -1) {
        perror("mkdir index/by-title");
        exit(EXIT_FAILURE);
    }
    if (mkdir("index/by-genre", 0755) == -1) {
        perror("mkdir index/by-genre");
        exit(EXIT_FAILURE);
    }

    /* Open index/by-visible-title as directory FD */
    index_dirfd = open("index/by-visible-title", O_DIRECTORY | O_RDONLY);
    if (index_dirfd == -1) {
        perror("open index/by-visible-title");
        exit(EXIT_FAILURE);
    }

    /* Walk the library directory */
    if (nftw("library", walk, 16, FTW_PHYS) == -1) {
        perror("nftw");
        close(index_dirfd);
        exit(EXIT_FAILURE);
    }

    close(index_dirfd);
}

// join 2 path. returned pointer is for newly allocated memory and must be freed
char* join_paths(const char* path1, const char* path2)
{
    char* res;
    const int l1 = strlen(path1);
    if (path1[l1 - 1] == '/')
    {
        res = malloc(strlen(path1) + strlen(path2) + 1);
        if (!res)
            ERR("malloc");
        strcpy(res, path1);
    }
    else
    {
        res = malloc(strlen(path1) + strlen(path2) + 2);  // additional space for "/"
        if (!res)
            ERR("malloc");
        strcpy(res, path1);
        res[l1] = '/';
        res[l1 + 1] = 0;
    }
    return strcat(res, path2);
}

void strip_newline(char *s)
{
    if (!s) return;
    size_t len = strlen(s);
    if (len > 0 && s[len - 1] == '\n')
        s[len - 1] = '\0';
}

void print_metadata(char* path)
{
    int fd = open(path, O_RDONLY);
    FILE* file = fdopen(fd, "r");
    char *buffer=NULL;
    size_t n=0;
    char *author = NULL;
    char *title  = NULL;
    char *genre  = NULL;
    while(getline(&buffer,&n, file )!=-1){
        strip_newline(buffer);

        
        if (strncmp(buffer, "author:", 7) == 0) {
            free(author);
            author = strdup(buffer + 7);
        }
        else if (strncmp(buffer, "title:", 6) == 0) {
            free(title);
            title = strdup(buffer + 6);
        }
        else if (strncmp(buffer, "genre:", 6) == 0) {
            free(genre);
            genre = strdup(buffer + 6);
        }
    }

    printf("Author: %s\n", author ? author : "missing!");
    printf("Title:  %s\n", title  ? title  : "missing!");
    printf("Genre:  %s\n", genre  ? genre  : "missing!");

    free(author);
    free(title);
    free(genre);
    free(buffer);
    fclose(file);
    close(fd);

}





void usage(int argc, char** argv)
{
    (void)argc;
    fprintf(stderr, "USAGE: %s path\n", argv[0]);
    exit(EXIT_FAILURE);
}

int main(int argc, char** argv) { 
    
    //if(argc!=2){usage(argc, argv);}

    //char* path = argv[1];
    build_by_visible_title_index();
    //print_metadata(path);
    return 0;
}
