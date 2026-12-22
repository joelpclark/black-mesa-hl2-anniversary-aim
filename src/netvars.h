// Reading Black Mesa's client entities through the standard Source interfaces, no SDK headers.
//
// Layouts verified against Black Mesa's client.dll on disk (2026-12-21, see research/findings.md):
//   IClientEntityList ("VClientEntityList003"): slot 3 GetClientEntity(int), slot 4 GetClientEntityFromHandle(handle)
//   C_BaseEntity: IClientNetworkable at +8, its slot 2 = GetClientClass()
//   ClientClass { create, createEvent, char* networkName, RecvTable* table, next, classID }
//   RecvTable   { RecvProp* props, int count, decoder, char* name, ... }
//   RecvProp    (0x3C bytes) name +0, type +4, dataTable +0x28, offset +0x2C
#pragma once

#include <cstdint>

namespace hl2aim {

struct RecvTable;

struct ClientClass {
    void* createFn;
    void* createEventFn;
    const char* networkName;
    RecvTable* table;
    ClientClass* next;
    int classId;
};

// Find the client entity list. False if client.dll isn't loaded or doesn't export it.
bool EntitiesInit();

uint8_t* EntityByIndex(int index);
uint8_t* EntityByHandle(uint32_t handle);  // nullptr for an invalid or stale handle
ClientClass* ClassOf(uint8_t* entity);

// Offset of a networked variable in this entity class (searching nested tables), or -1.
int NetvarOffset(ClientClass* cls, const char* name);

} // namespace hl2aim
