/* test_vm.c
 * gcc -std=c11 -g -Wall -Wextra -fsanitize=address,undefined test_vm.c vm.c network.c -lm -o test_vm
 */

#include "vm.h"
#include "opcode.h"
#include "network.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern bool object_equals(object_t *a, object_t *b);

static int passed = 0;
static int failed = 0;

#define CHECK(cond, name)                                     \
    do                                                        \
    {                                                         \
        if (cond)                                             \
        {                                                     \
            passed++;                                         \
            printf("ok   %s\n", name);                        \
        }                                                     \
        else                                                  \
        {                                                     \
            failed++;                                         \
            printf("FAIL %s (line %d)\n", name, __LINE__);    \
        }                                                     \
    } while (0)

#define CODE_MAX 512

typedef struct
{
    uint8_t code[CODE_MAX];
    size_t n;
} program_t;

static void op(program_t *p, uint8_t opcode)
{
    p->code[p->n++] = opcode;
}

static void push_int(program_t *p, int value)
{
    p->code[p->n++] = OP_PUSH_INT;
    memcpy(&p->code[p->n], &value, 4);
    p->n += 4;
}

static void push_float(program_t *p, float value)
{
    p->code[p->n++] = OP_PUSH_FLOAT;
    memcpy(&p->code[p->n], &value, 4);
    p->n += 4;
}

static void push_string(program_t *p, const char *text)
{
    uint32_t len = (uint32_t)strlen(text);
    p->code[p->n++] = OP_PUSH_STRING;
    memcpy(&p->code[p->n], &len, 4);
    p->n += 4;
    memcpy(&p->code[p->n], text, len);
    p->n += len;
}

static void build(program_t *p, uint8_t opcode, uint8_t count)
{
    p->code[p->n++] = opcode;
    p->code[p->n++] = count;
}

static size_t stack_depth(vm_t *vm)
{
    return vm->operand_stack->data.v_collection.length;
}

static object_t *stack_top(vm_t *vm)
{
    size_t len = stack_depth(vm);
    if (len == 0)
    {
        return NULL;
    }
    return vm->operand_stack->data.v_collection.data[len - 1];
}

static bool top_is_int(vm_t *vm, int expected)
{
    object_t *top = stack_top(vm);
    return top != NULL && top->kind == INTEGER && top->data.v_int == expected;
}

static bool top_is_float(vm_t *vm, float expected)
{
    object_t *top = stack_top(vm);
    return top != NULL && top->kind == FLOAT && fabsf(top->data.v_float - expected) < 1e-4f;
}

static vm_t *run(program_t *p)
{
    vm_t *vm = new_virtual_machine(p->code, p->n);
    if (vm != NULL)
    {
        run_vm(vm);
    }
    return vm;
}

static void test_arithmetic(void)
{
    printf("\n[arithmetic]\n");
    program_t p;
    vm_t *vm;

    p.n = 0;
    push_int(&p, 2);
    push_int(&p, 3);
    op(&p, OP_ADD);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(stack_depth(vm) == 1 && top_is_int(vm, 5), "add ints");
    vm_free(vm);

    p.n = 0;
    push_int(&p, 10);
    push_int(&p, 4);
    op(&p, OP_SUB);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(top_is_int(vm, 6), "sub order");
    vm_free(vm);

    p.n = 0;
    push_int(&p, 20);
    push_int(&p, 5);
    op(&p, OP_DIV);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(top_is_int(vm, 4), "div order");
    vm_free(vm);

    p.n = 0;
    push_int(&p, 2);
    push_float(&p, 1.5f);
    op(&p, OP_MUL);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(top_is_float(vm, 3.0f), "int * float promotion");
    vm_free(vm);

    // 2x^2 - 3x + 7 at x = 6
    p.n = 0;
    push_int(&p, 6);
    push_int(&p, 6);
    op(&p, OP_MUL);
    push_int(&p, 2);
    op(&p, OP_MUL);
    push_int(&p, 6);
    push_int(&p, 3);
    op(&p, OP_MUL);
    op(&p, OP_SUB);
    push_int(&p, 7);
    op(&p, OP_ADD);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(stack_depth(vm) == 1 && top_is_int(vm, 61), "poly 2x^2 - 3x + 7");
    vm_free(vm);

    p.n = 0;
    push_int(&p, 1);
    push_int(&p, 0);
    op(&p, OP_DIV);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(stack_depth(vm) == 0, "div by zero");
    vm_free(vm);
}

static void test_heap_types(void)
{
    printf("\n[heap types]\n");
    program_t p;
    vm_t *vm;
    object_t *top;

    p.n = 0;
    push_string(&p, "Ghost");
    push_string(&p, " VM");
    op(&p, OP_ADD);
    op(&p, OP_HALT);
    vm = run(&p);
    top = stack_top(vm);
    CHECK(top != NULL && top->kind == STRING && strcmp(top->data.v_string, "Ghost VM") == 0,
          "string concat");
    vm_free(vm);

    p.n = 0;
    push_int(&p, 100);
    push_float(&p, 3.5f);
    push_string(&p, "x");
    build(&p, OP_BUILD_COLLECTION, 3);
    op(&p, OP_HALT);
    vm = run(&p);
    top = stack_top(vm);
    CHECK(stack_depth(vm) == 1 && top != NULL && top->kind == COLLECTION &&
              top->data.v_collection.length == 3,
          "build_collection len");
    CHECK(top != NULL && top->data.v_collection.data[0]->kind == INTEGER &&
              top->data.v_collection.data[0]->data.v_int == 100,
          "collection push order");
    vm_free(vm);

    p.n = 0;
    push_float(&p, 3.0f);
    push_float(&p, 1.0f);
    push_float(&p, 4.0f);
    build(&p, OP_BUILD_VECTOR, 3);
    push_int(&p, 10);
    op(&p, OP_ADD);
    op(&p, OP_HALT);
    vm = run(&p);
    top = stack_top(vm);
    CHECK(top != NULL && top->kind == VECTOR && top->data.v_vector.dimensions == 3 &&
              top->data.v_vector.coords[0] == 13.0f && top->data.v_vector.coords[2] == 14.0f,
          "vector + scalar broadcast");
    vm_free(vm);
}

static void test_equals(void)
{
    printf("\n[equals]\n");
    program_t p;
    vm_t *vm;

    p.n = 0;
    push_int(&p, 4);
    push_int(&p, 4);
    op(&p, OP_EQUALS);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(stack_depth(vm) == 1 && top_is_int(vm, 1), "int eq true");
    vm_free(vm);

    p.n = 0;
    push_int(&p, 4);
    push_int(&p, 3);
    op(&p, OP_EQUALS);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(top_is_int(vm, 0), "int eq false");
    vm_free(vm);

    p.n = 0;
    push_int(&p, 1);
    push_float(&p, 1.0f);
    op(&p, OP_EQUALS);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(top_is_int(vm, 0), "int vs float eq");
    vm_free(vm);

    p.n = 0;
    push_float(&p, 0.1f);
    push_float(&p, 0.2f);
    op(&p, OP_ADD);
    push_float(&p, 0.3f);
    op(&p, OP_EQUALS);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(top_is_int(vm, 1), "float eq tolerance");
    vm_free(vm);

    p.n = 0;
    push_string(&p, "ghost");
    push_string(&p, "ghost");
    op(&p, OP_EQUALS);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(top_is_int(vm, 1), "string eq true");
    vm_free(vm);

    p.n = 0;
    push_string(&p, "ghost");
    push_string(&p, "Ghost");
    op(&p, OP_EQUALS);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(top_is_int(vm, 0), "string eq case");
    vm_free(vm);

    p.n = 0;
    push_int(&p, 1);
    push_int(&p, 2);
    build(&p, OP_BUILD_COLLECTION, 2);
    push_int(&p, 1);
    push_int(&p, 2);
    build(&p, OP_BUILD_COLLECTION, 2);
    op(&p, OP_EQUALS);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(top_is_int(vm, 1), "collection eq true");
    vm_free(vm);

    p.n = 0;
    push_int(&p, 1);
    push_int(&p, 2);
    build(&p, OP_BUILD_COLLECTION, 2);
    push_int(&p, 2);
    push_int(&p, 1);
    build(&p, OP_BUILD_COLLECTION, 2);
    op(&p, OP_EQUALS);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(top_is_int(vm, 0), "collection eq order");
    vm_free(vm);

    p.n = 0;
    push_float(&p, 1.0f);
    push_float(&p, 2.0f);
    build(&p, OP_BUILD_VECTOR, 2);
    push_float(&p, 1.0f);
    push_float(&p, 2.0f);
    push_float(&p, 3.0f);
    build(&p, OP_BUILD_VECTOR, 3);
    op(&p, OP_EQUALS);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(top_is_int(vm, 0), "vector eq dim mismatch");
    vm_free(vm);

    p.n = 0;
    push_int(&p, 7);
    op(&p, OP_EQUALS);
    op(&p, OP_HALT);
    vm = run(&p);
    CHECK(stack_depth(vm) == 0, "equals underflow");
    vm_free(vm);

    CHECK(object_equals(NULL, NULL) == false, "object_equals null");
}

static void test_malformed(void)
{
    printf("\n[malformed]\n");
    vm_t *vm;

    // regression: 0xFFFFFFFF length used to slip past bounds check
    uint8_t neg[] = {OP_PUSH_STRING, 0xFF, 0xFF, 0xFF, 0xFF, 'h', 'i', OP_PRINT, OP_HALT};
    vm = new_virtual_machine(neg, sizeof(neg));
    run_vm(vm);
    CHECK(stack_depth(vm) == 0, "push_string len 0xFFFFFFFF");
    vm_free(vm);

    uint8_t long_len[] = {OP_PUSH_STRING, 10, 0, 0, 0, 'h', 'i', OP_HALT};
    vm = new_virtual_machine(long_len, sizeof(long_len));
    run_vm(vm);
    CHECK(stack_depth(vm) == 0, "push_string len oob");
    vm_free(vm);

    uint8_t trunc_int[] = {OP_PUSH_INT, 1, 2};
    vm = new_virtual_machine(trunc_int, sizeof(trunc_int));
    run_vm(vm);
    CHECK(stack_depth(vm) == 0, "truncated push_int");
    vm_free(vm);

    uint8_t trunc_float[] = {OP_PUSH_FLOAT, 0};
    vm = new_virtual_machine(trunc_float, sizeof(trunc_float));
    run_vm(vm);
    CHECK(stack_depth(vm) == 0, "truncated push_float");
    vm_free(vm);

    uint8_t no_halt[] = {OP_PUSH_INT, 5, 0, 0, 0};
    vm = new_virtual_machine(no_halt, sizeof(no_halt));
    run_vm(vm);
    CHECK(vm->ip == sizeof(no_halt), "missing halt");
    vm_free(vm);

    uint8_t unknown[] = {0xEE, OP_HALT};
    vm = new_virtual_machine(unknown, sizeof(unknown));
    run_vm(vm);
    CHECK(vm->ip == 1, "unknown opcode");
    vm_free(vm);

    uint8_t underflow[] = {OP_PUSH_INT, 1, 0, 0, 0, OP_BUILD_COLLECTION, 3, OP_HALT};
    vm = new_virtual_machine(underflow, sizeof(underflow));
    run_vm(vm);
    CHECK(stack_depth(vm) == 1, "build_collection underflow");
    vm_free(vm);
}

static opcodebatch *new_batch(uint32_t id)
{
    opcodebatch *b = malloc(sizeof(opcodebatch) + BATCH_SIZE_MAX);
    b->batch_id = id;
    b->write_head = 0;
    return b;
}

static void test_network(void)
{
    printf("\n[network]\n");

    opcodebatch *batches[2];
    batches[0] = new_batch(7);
    batches[1] = new_batch(8);
    emit_int(batches[0], 4);
    emit_int(batches[0], 4);
    emit_instructions(batches[0], OP_EQUALS);
    emit_instructions(batches[0], OP_HALT);
    emit_string(batches[1], 5, "ghost");
    emit_instructions(batches[1], OP_HALT);

    packagerResult packet = packager(batches, 2);
    CHECK(packet.error == 0 && packet.buff != NULL, "packager ok");

    ParserResult parsed = parser(packet.buff, packet.size);
    CHECK(parsed.error == 0 && parsed.batch_count == 2, "parser ok");
    CHECK(parsed.batches[1]->batch_id == 8 &&
              parsed.batches[1]->write_head == batches[1]->write_head,
          "parser second batch");

    vm_t *vm = new_virtual_machine(parsed.batches[0]->opcodes, parsed.batches[0]->write_head);
    run_vm(vm);
    CHECK(top_is_int(vm, 1), "packet bytecode exec");
    vm_free(vm);
    free(parsed.batches);

    // flip payload byte to break checksum
    packet.buff[packet.size - 1] ^= 0x01;
    ParserResult tampered = parser(packet.buff, packet.size);
    CHECK(tampered.error == 1, "corrupted checksum");

    packet.buff[packet.size - 1] ^= 0x01;
    packet.buff[0] = 'X';
    ParserResult bad_magic = parser(packet.buff, packet.size);
    CHECK(bad_magic.error == 1, "bad magic");

    free(packet.buff);
    free(batches[0]);
    free(batches[1]);
}

int main(void)
{
    test_arithmetic();
    test_heap_types();
    test_equals();
    test_malformed();
    test_network();

    printf("\n%d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
