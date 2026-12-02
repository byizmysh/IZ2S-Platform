// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_view.hpp"

namespace LayeredFs {
namespace {

constexpr char SignedPolicyName[] = "main.npdm";

bool validName(const char* name) {
    if (!name || !name[0]) {
        return false;
    }
    for (size_t index = 0; index < CodeFsNameCapacity; index++) {
        const char ch = name[index];
        if (ch == '\0') {
            return true;
        }
        if (ch == '/' || ch == '\\') {
            return false;
        }
    }
    return false;
}

bool sameName(const char* left, const char* right) {
    for (size_t index = 0; index < CodeFsNameCapacity; index++) {
        if (left[index] != right[index]) {
            return false;
        }
        if (left[index] == '\0') {
            return true;
        }
    }
    return false;
}

void copyName(char (&destination)[CodeFsNameCapacity], const char* source) {
    for (size_t index = 0; index < CodeFsNameCapacity; index++) {
        destination[index] = source[index];
        if (source[index] == '\0') {
            return;
        }
    }
}

size_t findName(const CodeFsViewEntry* entries, size_t count, const char* name) {
    for (size_t index = 0; index < count; index++) {
        if (sameName(entries[index].name, name)) {
            return index;
        }
    }
    return count;
}

// Loader's module names: subsdk0 to subsdk9. On Switch 2, Loader stops at
// the first of them that the ExeFS does not have.
constexpr char ModulePrefix[] = "subsdk";
constexpr size_t ModulePrefixLength = sizeof(ModulePrefix) - 1;
constexpr uint32_t ModuleSlots = 10;

/// The slot of a module name: 3 for "subsdk3". False for any other name.
bool moduleSlot(const char* name, uint32_t* out_slot) {
    for (size_t index = 0; index < ModulePrefixLength; index++) {
        if (name[index] != ModulePrefix[index]) {
            return false;
        }
    }
    const char digit = name[ModulePrefixLength];
    if (digit < '0' || digit > '9' || name[ModulePrefixLength + 1] != '\0') {
        return false;
    }
    *out_slot = static_cast<uint32_t>(digit - '0');
    return true;
}

void setModuleName(char (&name)[CodeFsNameCapacity], uint32_t slot) {
    for (size_t index = 0; index < ModulePrefixLength; index++) {
        name[index] = ModulePrefix[index];
    }
    name[ModulePrefixLength] = static_cast<char>('0' + slot);
    name[ModulePrefixLength + 1] = '\0';
}

/// The view entry that a mod gives the module name of @p slot, or null.
CodeFsViewEntry* findModModule(CodeFsViewEntry* entries, size_t count, uint32_t slot) {
    for (size_t index = 0; index < count; index++) {
        uint32_t entry_slot = 0;
        if (entries[index].source != CodeFsSource::Native &&
            moduleSlot(entries[index].name, &entry_slot) && entry_slot == slot) {
            return &entries[index];
        }
    }
    return nullptr;
}

/// Gives the mod's modules consecutive slots after the game's own, because
/// Switch 2's Loader stops at the first missing slot. The game's modules
/// keep their names. The mod's take the lowest free slots, in the order of
/// their own numbers, so that a mod can name its module subsdk9 as on
/// Switch 1. A slot never moves above the module's own number, so no
/// renamed module takes a name that a later one still has.
void numberModules(CodeFsViewEntry* entries, size_t count) {
    bool taken[ModuleSlots] = {};
    for (size_t index = 0; index < count; index++) {
        uint32_t slot = 0;
        if (entries[index].source == CodeFsSource::Native &&
            moduleSlot(entries[index].name, &slot)) {
            taken[slot] = true;
        }
    }
    uint32_t free_slot = 0;
    for (uint32_t slot = 0; slot < ModuleSlots; slot++) {
        CodeFsViewEntry* module = findModModule(entries, count, slot);
        if (!module) {
            continue;
        }
        while (taken[free_slot]) {
            free_slot++;
        }
        taken[free_slot] = true;
        setModuleName(module->name, free_slot);
    }
}

/// The lowest subsdk slot that no entry of the view holds, or ModuleSlots.
uint32_t lowestFreeModuleSlot(const CodeFsViewEntry* entries, size_t count) {
    bool taken[ModuleSlots] = {};
    for (size_t index = 0; index < count; index++) {
        uint32_t slot = 0;
        if (moduleSlot(entries[index].name, &slot)) {
            taken[slot] = true;
        }
    }
    uint32_t slot = 0;
    while (slot < ModuleSlots && taken[slot]) {
        slot++;
    }
    return slot;
}

bool repeatsEarlierName(const CodeFsFileSpec* files, size_t index) {
    for (size_t previous = 0; previous < index; previous++) {
        if (sameName(files[previous].name, files[index].name)) {
            return true;
        }
    }
    return false;
}

/// Builds the view in place, one source at a time.
class ViewBuilder {
  public:
    ViewBuilder(CodeFsViewEntry* entries, size_t capacity)
        : entries_(entries), capacity_(capacity) {}

    size_t count() const { return count_; }

    /// Adds a file, or replaces the source of the entry with its name.
    CodeFsViewResult put(const CodeFsFileSpec& file, CodeFsSource source,
                         uint32_t source_index) {
        const size_t found = findName(entries_, count_, file.name);
        if (found == count_) {
            if (count_ == capacity_) {
                return CodeFsViewResult::CapacityExceeded;
            }
            copyName(entries_[count_++].name, file.name);
        }
        CodeFsViewEntry& entry = entries_[found];
        entry.size = file.size;
        entry.source = source;
        entry.source_index = source_index;
        return CodeFsViewResult::Success;
    }

    void remove(const char* name) {
        const size_t found = findName(entries_, count_, name);
        if (found == count_) {
            return;
        }
        // Field by field: the FS resident has no memcpy for a struct copy.
        for (size_t next = found + 1; next < count_; next++) {
            CodeFsViewEntry& destination = entries_[next - 1];
            const CodeFsViewEntry& source = entries_[next];
            copyName(destination.name, source.name);
            destination.size = source.size;
            destination.source = source.source;
            destination.source_index = source.source_index;
        }
        count_--;
    }

  private:
    CodeFsViewEntry* entries_;
    size_t capacity_;
    size_t count_ = 0;
};

/// Checks one source's names and puts its files into the view, skipping a
/// policy of its own unless with_policy is set.
CodeFsViewResult putFiles(ViewBuilder& view, const CodeFsFileSpec* files,
                          size_t count, CodeFsSource source,
                          bool with_policy) {
    for (size_t index = 0; index < count; index++) {
        const CodeFsFileSpec& file = files[index];
        if (!validName(file.name)) {
            return CodeFsViewResult::InvalidName;
        }
        if (repeatsEarlierName(files, index)) {
            return CodeFsViewResult::DuplicateName;
        }
        if (!with_policy && sameName(file.name, SignedPolicyName)) {
            continue;
        }
        const CodeFsViewResult result =
            view.put(file, source, static_cast<uint32_t>(index));
        if (result != CodeFsViewResult::Success) {
            return result;
        }
    }
    return CodeFsViewResult::Success;
}

} // namespace

CodeFsViewResult buildCodeFsView(const CodeFsViewSources& sources,
                                 CodeFsViewEntry* entries, size_t capacity,
                                 size_t* out_count) {
    if (!out_count || (!sources.native && sources.native_count) ||
        (!sources.package && sources.package_count) ||
        (!sources.loose && sources.loose_count) ||
        (!sources.stubs && sources.stub_count) ||
        (!entries && capacity) || sources.package_count > UINT32_MAX ||
        sources.loose_count > UINT32_MAX) {
        return CodeFsViewResult::InvalidInput;
    }
    ViewBuilder view(entries, capacity);

    // The native files, or with a package only the native signed policy.
    for (size_t index = 0; index < sources.native_count; index++) {
        const CodeFsFileSpec& file = sources.native[index];
        if (!validName(file.name)) {
            return CodeFsViewResult::InvalidName;
        }
        if (repeatsEarlierName(sources.native, index)) {
            return CodeFsViewResult::DuplicateName;
        }
        if (sources.has_package && !sameName(file.name, SignedPolicyName)) {
            continue;
        }
        const CodeFsViewResult result = view.put(file, CodeFsSource::Native, 0);
        if (result != CodeFsViewResult::Success) {
            return result;
        }
    }

    CodeFsViewResult result = putFiles(view, sources.package,
                                       sources.package_count,
                                       CodeFsSource::Package, false);
    if (result != CodeFsViewResult::Success) {
        return result;
    }

    // Stubs hide files from either, but never the policy.
    for (size_t index = 0; index < sources.stub_count; index++) {
        const char* name = sources.stubs[index];
        if (!validName(name)) {
            return CodeFsViewResult::InvalidName;
        }
        if (!sameName(name, SignedPolicyName)) {
            view.remove(name);
        }
    }

    result = putFiles(view, sources.loose, sources.loose_count,
                      CodeFsSource::Loose, sources.loose_policy);
    if (result != CodeFsViewResult::Success) {
        return result;
    }
    numberModules(entries, view.count());
    *out_count = view.count();
    return CodeFsViewResult::Success;
}

bool addCodeFsModule(CodeFsViewEntry* entries, size_t capacity, size_t* count,
                     uint64_t size) {
    if (!entries || !count || *count >= capacity) {
        return false;
    }
    const uint32_t slot = lowestFreeModuleSlot(entries, *count);
    if (slot == ModuleSlots) {
        return false;
    }
    CodeFsViewEntry& entry = entries[*count];
    setModuleName(entry.name, slot);
    entry.size = size;
    entry.source = CodeFsSource::Module;
    entry.source_index = 0;
    (*count)++;
    return true;
}

const CodeFsViewEntry* findCodeFsViewEntry(const CodeFsViewEntry* entries,
                                          size_t count,
                                          const char* path) {
    const char* name = codeFsRootName(path);
    if ((!entries && count) || !name) {
        return nullptr;
    }
    const size_t index = findName(entries, count, name);
    return index == count ? nullptr : &entries[index];
}

const char* codeFsRootName(const char* path) {
    if (!path || path[0] != '/' || !validName(path + 1)) {
        return nullptr;
    }
    return path + 1;
}

} // namespace LayeredFs
