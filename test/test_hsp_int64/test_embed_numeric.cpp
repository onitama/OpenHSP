// Exercise the embed parameter stack without graphics or generated task code.
#include <cassert>
#include <cstdint>
#include <iostream>

#include "../../src/hsp3embed/hspvar_util.cpp"

extern void HspVarInt_Init(HspVarProc *);
extern void HspVarInt64_Init(HspVarProc *);
extern void HspVarDouble_Init(HspVarProc *);
extern void HspVarStr_Init(HspVarProc *);

CHSP3_TASK __HspTaskFunc[] = {nullptr};
int code_event(int, HSPPTRINT, HSPPTRINT, void *) { return 0; }
ptrdiff_t dpm_read(char *, void *, ptrdiff_t, ptrdiff_t) { return 0; }
ptrdiff_t dpm_exist(char *) { return -1; }
void hsp3typeinit_intcmd(HSP3TYPEINFO *) {}
void hsp3typeinit_intfunc(HSP3TYPEINFO *) {}

static void push_int64(int64_t value)
{
    StackPush(HSPVAR_FLAG_INT64, (char *)&value, sizeof(value));
}

template <typename Action>
static void expect_error(HSPERROR expected, Action action)
{
    bool matched = false;
    try {
        action();
    } catch (HSPERROR error) {
        matched = error == expected;
    }
    assert(matched);
    StackReset();
}

template <typename Getter>
static void expect_type_mismatch(Getter getter)
{
    char value[] = "42";
    StackPushStr(value);
    expect_error(HSPERR_TYPE_MISMATCH, getter);
}

int main()
{
    HSPCTX context = {};
    code_setctx(&context);
    code_init();
    HspVarCoreRegisterType(HSPVAR_FLAG_INT, HspVarInt_Init);
    HspVarCoreRegisterType(HSPVAR_FLAG_INT64, HspVarInt64_Init);
    HspVarCoreRegisterType(HSPVAR_FLAG_DOUBLE, HspVarDouble_Init);
    HspVarCoreRegisterType(HSPVAR_FLAG_STR, HspVarStr_Init);
    code_resetctx(&context);
    hspctx = &context;

    push_int64(42);
    assert(code_geti() == 42);
    push_int64(-42);
    assert(code_getdi(9) == -42);
    assert(code_getdi(9) == 9);
    push_int64(INT64_C(4294967297));
    assert(code_geti() == 1);
    push_int64(INT64_C(4294967296));
    assert(code_getl() == INT64_C(4294967296));
    push_int64(INT64_C(-4294967296));
    assert(code_getdl(9) == INT64_C(-4294967296));
    assert(code_getdl(INT64_C(4294967296)) == INT64_C(4294967296));
    assert(context.exinfo2->HspFunc_prm_getl == code_getl);
    assert(context.exinfo2->HspFunc_prm_getdl == code_getdl);
    push_int64(INT64_C(4294967296));
    assert(context.exinfo2->HspFunc_prm_getl() == INT64_C(4294967296));
    assert(context.exinfo2->HspFunc_prm_getdl(INT64_C(-4294967296)) == INT64_C(-4294967296));
    push_int64(INT64_C(4294967296));
    assert(code_getd() == 4294967296.0);
    push_int64(-42);
    assert(code_getdd(9.5) == -42.0);
    assert(code_getdd(9.5) == 9.5);
    StackPushi(42);
    assert(code_getl() == 42);
    StackPushd(42.5);
    assert(code_getl() == 42);
    StackPushd(42.5);
    assert(code_geti() == 42);
    StackPushi(42);
    assert(code_getd() == 42.0);

    expect_type_mismatch([] { code_geti(); });
    expect_type_mismatch([] { code_getdi(0); });
    expect_type_mismatch([] { code_getl(); });
    expect_type_mismatch([] { code_getdl(0); });
    expect_type_mismatch([] { code_getd(); });
    expect_type_mismatch([] { code_getdd(0); });

    STMDATA parameter = {};
    int64_t value = INT64_C(4294967297);
    parameter.type = HSPVAR_FLAG_INT64;
    parameter.ptr = (char *)&value;
    context.prmstack = &parameter;
    context.prmstack_max = 1;
    PushFuncPrmI(0);
    assert(code_geti() == 1);
    PushFuncPrmD(0);
    assert(code_getd() == 4294967297.0);
    PushFuncPrmI(1);
    assert(code_geti() == 0);
    PushFuncPrmD(1);
    assert(code_getd() == 0.0);

    PVal variable = {};
    variable.flag = HSPVAR_FLAG_INT;
    variable.mode = HSPVAR_MODE_NONE;
    HspVarCoreClear(&variable, HSPVAR_FLAG_INT64);
    *(int64_t *)variable.pt = -42;
    parameter.type = HSPVAR_FLAG_VAR;
    parameter.pval = &variable;
    parameter.ival = 0;
    PushFuncPrmI(0);
    assert(code_geti() == -42);
    PushFuncPrmD(0);
    assert(code_getd() == -42.0);
    HspVarCoreDispose(&variable);

    push_int64(INT64_C(4294967296));
    assert(!HspIf());
    push_int64(INT64_C(-4294967296));
    assert(!HspIf());
    push_int64(0);
    assert(HspIf());

    PVal array = {};
    array.flag = HSPVAR_FLAG_INT;
    array.mode = HSPVAR_MODE_NONE;
    HspVarCoreDim(&array, HSPVAR_FLAG_INT, 2, 2, 0, 0);
    StackPushi(42);
    push_int64(1);
    push_int64(1);
    VarSet(&array, 2);
    push_int64(1);
    push_int64(1);
    PushVar(&array, 2);
    assert(code_geti() == 42);
    StackPushi(43);
    push_int64(2);
    push_int64(1);
    VarSet(&array, 2);
    push_int64(2);
    push_int64(1);
    PushVar(&array, 2);
    assert(code_geti() == 43);
    for (int64_t bad : {INT64_C(-1), static_cast<int64_t>(INT_MAX), INT64_C(4294967296)}) {
        push_int64(bad);
        expect_error(HSPERR_ARRAY_OVERFLOW, [&] { PushVar(&array, 1); });
    }
    StackPushd(1.0);
    expect_error(HSPERR_TYPE_MISMATCH, [&] { PushVar(&array, 1); });
    HspVarCoreDispose(&array);

    context.cmdline = sbAlloc(1);
    context.stmp = sbAlloc(1);
    context.fnbuffer = sbAlloc(1);
    context.refstr = sbAlloc(1);
    code_bye();
    std::cout << "embed numeric parameters: OK\n";
}
