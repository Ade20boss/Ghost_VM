// neg.c
#include "vm.h"
#include <stdint.h>
#include <stdio.h>
int main(void)
{
    uint8_t code[] = {0x03, 0xFF, 0xFF, 0xFF, 0xFF, 'h', 'i', 0x0A, 0x00};
    vm_t *vm = new_virtual_machine(code, sizeof code);
    run_vm(vm);
    vm_free(vm);
    puts("survived");
    return 0;
}
