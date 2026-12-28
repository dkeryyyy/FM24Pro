#include <mach-o/dyld.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include "fm24_progression_patch_arm64.h"
int main(int argc, char **argv) {
    if(argc!=2) return 2;
    int linked=0;
    for(uint32_t i=0;i<_dyld_image_count();i++) {
        if (!strcmp(_dyld_get_image_name(i),argv[1])) linked=1;
    }
    if(!linked || !fm24_arm64_text_patch_allowed()) return 3;
    printf("PASS isolated test host: library loaded, signed runtime capability present\n");
    return 0;
}
