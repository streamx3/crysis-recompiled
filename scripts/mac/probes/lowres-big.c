/* lowres-big.c: a library of 512 MiB for lowres.c to load. The size is a zero-fill array: the loader
   reserves it like code, without a 512 MiB file. */
#define LR_BIG (512ul << 20)
static char lr_big_bss[LR_BIG];
__attribute__((visibility("default"))) void *lr_big_start(void) {
    return lr_big_bss;
}
__attribute__((visibility("default"))) unsigned long lr_big_size(void) {
    return LR_BIG;
}
