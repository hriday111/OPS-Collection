#define _XOPEN_SOURCE 700

#include <ftw.h>
#include <stdio.h>

int callback(const char *fpath,
             const struct stat *sb,
             int typeflag,
             struct FTW *ftwbuf)
{
    (void)sb;
    (void)ftwbuf;

    printf("%s\n", fpath);
    return 0;  // continue walking
}

int main(int argc, char *argv[])
{
    if (argc != 2) return 1;

    nftw(argv[1], callback, 10, FTW_PHYS);
    return 0;
}
