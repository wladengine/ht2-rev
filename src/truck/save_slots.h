#pragma once

struct IStorage;
struct SaveSlot {
    wchar_t name[32]; // Compound file element names have at most 31 characters.
    char localTime[20];
};

typedef void (*SaveSlotVisitor)(const SaveSlot&, void*);
long ReadSaveSlots(IStorage* games, SaveSlotVisitor visit, void* context);
