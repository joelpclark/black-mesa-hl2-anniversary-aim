#include "netvars.h"

#include <windows.h>
#include <cstring>

namespace hl2aim {

struct RecvProp {                  // Source SDK 2013 dt_recv.h, 0x3C bytes
    const char* name;              // +0x00
    int type;                      // +0x04  (6 = DPT_DataTable)
    int flags;                     // +0x08
    int stringBufferSize;          // +0x0C
    int insideArray;               // +0x10
    const void* extraData;         // +0x14
    RecvProp* arrayProp;           // +0x18
    void* arrayLengthProxy;        // +0x1C
    void* proxyFn;                 // +0x20
    void* dataTableProxyFn;        // +0x24
    RecvTable* dataTable;          // +0x28
    int offset;                    // +0x2C
    int elementStride;             // +0x30
    int elements;                  // +0x34
    const char* parentArrayName;   // +0x38
};
static_assert(sizeof(RecvProp) == 0x3C, "RecvProp layout");

struct RecvTable {
    RecvProp* props;
    int count;
    void* decoder;
    const char* name;
};

namespace {

constexpr int kDptDataTable = 6;
void* g_entityList = nullptr;

using GetByIndexFn = uint8_t*(__fastcall*)(void* self, void* edx, int index);
using GetByHandleFn = uint8_t*(__fastcall*)(void* self, void* edx, uint32_t handle);
using GetClassFn = ClientClass*(__fastcall*)(void* self, void* edx);

int FindIn(RecvTable* table, const char* name, int depth) {
    if (!table || depth > 16 || table->count < 0 || table->count > 4096) return -1;
    for (int i = 0; i < table->count; ++i) {
        RecvProp* p = &table->props[i];
        if (p->name && std::strcmp(p->name, name) == 0) return p->offset;
    }
    for (int i = 0; i < table->count; ++i) {
        RecvProp* p = &table->props[i];
        if (p->type == kDptDataTable && p->dataTable) {
            int inner = FindIn(p->dataTable, name, depth + 1);
            if (inner >= 0) return p->offset + inner;
        }
    }
    return -1;
}

} // namespace

bool EntitiesInit() {
    if (g_entityList) return true;
    HMODULE client = GetModuleHandleA("client.dll");
    if (!client) return false;
    using CreateInterfaceFn = void*(__cdecl*)(const char*, int*);
    auto create = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(client, "CreateInterface"));
    if (!create) return false;
    g_entityList = create("VClientEntityList003", nullptr);
    return g_entityList != nullptr;
}

uint8_t* EntityByIndex(int index) {
    if (!g_entityList) return nullptr;
    auto fn = reinterpret_cast<GetByIndexFn>((*reinterpret_cast<void***>(g_entityList))[3]);
    __try {
        return fn(g_entityList, nullptr, index);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

uint8_t* EntityByHandle(uint32_t handle) {
    if (!g_entityList || handle == 0xFFFFFFFFu) return nullptr;
    auto fn = reinterpret_cast<GetByHandleFn>((*reinterpret_cast<void***>(g_entityList))[4]);
    __try {
        return fn(g_entityList, nullptr, handle);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

ClientClass* ClassOf(uint8_t* entity) {
    if (!entity) return nullptr;
    void* networkable = entity + 8;
    __try {
        auto fn = reinterpret_cast<GetClassFn>((*reinterpret_cast<void***>(networkable))[2]);
        return fn(networkable, nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

int NetvarOffset(ClientClass* cls, const char* name) {
    if (!cls) return -1;
    __try {
        return FindIn(cls->table, name, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

} // namespace hl2aim
