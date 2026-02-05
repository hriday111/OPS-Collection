#include "risk.h"

void usage(int argc, char** argv)
{
    fprintf(stderr, "USAGE: %s levelname.risk\n", argv[0]);
    exit(EXIT_FAILURE);
}

int main(int argc, char** argv) {


    if(argc!=2){usage(argc, argv);}
    int num_regions = 0;
    region_t* regions = load_regions(argv[1], &num_regions);
    srand(time(NULL));
    int start_field = rand()%num_regions;
    regions[start_field].owner='A';
}
