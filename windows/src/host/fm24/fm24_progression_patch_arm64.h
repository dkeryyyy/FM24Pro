#ifndef FMPRO_FM24_PROGRESSION_PATCH_ARM64_H
#define FMPRO_FM24_PROGRESSION_PATCH_ARM64_H

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <CoreFoundation/CoreFoundation.h>
#include <Security/SecTask.h>
#include <dlfcn.h>
#include <libkern/OSCacheControl.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#endif
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>
extern int csops(pid_t pid, unsigned int operation, void *value, size_t size);
#endif

typedef struct {
    uint32_t offset, word;
} Fm24Arm64Guard;

typedef struct {
    Fm24Arm64Guard site;
    uintptr_t replacement;
    uintptr_t *original;
    bool link;
} Fm24Arm64Hook;

typedef struct {
    uint32_t offset, original;
    uintptr_t replacement;
} Fm24Arm64Slot;

enum { FM24_ARM64_MAX_SITES = 24, FM24_ARM64_ISLAND_STRIDE = 24 };

#ifndef _WIN32
/* VM protections can succeed on a hardened process that the kernel later
 * terminates on execution of a modified page. Check its entitlement first. */
static inline bool fm24_arm64_text_patch_allowed(void) {
    enum { CS_OPS_STATUS = 0, CS_RUNTIME = 0x10000 };
    uint32_t flags;
    if (csops(getpid(), CS_OPS_STATUS, &flags, sizeof flags) != 0) {
        return false;
    }
    if (!(flags & CS_RUNTIME)) {
        return true;
    }
    void *security = dlopen("/System/Library/Frameworks/Security.framework/Security",
                            RTLD_LAZY | RTLD_LOCAL);
    if (!security) {
        return false;
    }
    SecTaskRef (*task_create)(CFAllocatorRef) = dlsym(security, "SecTaskCreateFromSelf");
    CFTypeRef (*copy_entitlement)(SecTaskRef, CFStringRef, CFErrorRef *) =
        dlsym(security, "SecTaskCopyValueForEntitlement");
    CFStringRef (*string_create)(CFAllocatorRef, const char *, CFStringEncoding) =
        dlsym(security, "CFStringCreateWithCString");
    void (*release)(CFTypeRef) = dlsym(security, "CFRelease");
    const CFBooleanRef *boolean_true = dlsym(security, "kCFBooleanTrue");
    bool allowed = false;
    if (task_create && copy_entitlement && string_create && release && boolean_true) {
        SecTaskRef task = task_create(NULL);
        CFStringRef key = string_create(NULL, "com.apple.security.cs.allow-unsigned-executable-memory",
                                        kCFStringEncodingUTF8);
        if (task && key) {
            CFTypeRef value = copy_entitlement(task, key, NULL);
            allowed = value == *boolean_true;
            if (value) {
                release(value);
            }
        }
        if (key) {
            release(key);
        }
        if (task) {
            release(task);
        }
    }
    dlclose(security);
    return allowed;
}

static inline bool fm24_arm64_branch(uintptr_t pc, uintptr_t target, bool link, uint32_t *word) {
    const int64_t distance = (int64_t)target - (int64_t)pc;
    if ((distance & 3) || distance < -INT64_C(0x8000000) || distance >= INT64_C(0x8000000)) {
        return false;
    }
    *word = (link ? UINT32_C(0x94000000) : UINT32_C(0x14000000)) |
        ((uint32_t)(distance / 4) & UINT32_C(0x03ffffff));
    return true;
}

static inline bool fm24_arm64_guard(uintptr_t image, Fm24Arm64Guard guard) {
    const uint32_t actual = *(const uint32_t *)(image + guard.offset);
    if (actual == guard.word) {
        return true;
    }
    fprintf(stderr, "[FMPro] FM24 progression skipped: 0x%x expected %08x, found %08x\n",
            guard.offset, guard.word, actual);
    return false;
}

static inline bool fm24_arm64_reachable(uintptr_t image, const Fm24Arm64Hook *hooks,
                                       size_t count, mach_vm_address_t island) {
    for (size_t i = 0; i < count; ++i) {
        const uintptr_t site = image + hooks[i].site.offset;
        const uintptr_t stub = island + i * FM24_ARM64_ISLAND_STRIDE;
        uint32_t word;
        if (!fm24_arm64_branch(site, stub, hooks[i].link, &word) ||
            (hooks[i].original && !fm24_arm64_branch(stub + 20, site + 4, false, &word))) {
            return false;
        }
    }
    return true;
}

static inline mach_vm_address_t fm24_arm64_allocate_island(uintptr_t image,
        const Fm24Arm64Hook *hooks, size_t count) {
    const mach_port_t task = mach_task_self();
    mach_vm_address_t page = 0;
    if (mach_vm_allocate(task, &page, vm_page_size, VM_FLAGS_ANYWHERE) == KERN_SUCCESS) {
        if (fm24_arm64_reachable(image, hooks, count, page)) {
            return page;
        }
        mach_vm_deallocate(task, page, vm_page_size);
    }

    uintptr_t low = 0, high = UINTPTR_MAX;
    for (size_t i = 0; i < count; ++i) {
        const uintptr_t site = image + hooks[i].site.offset;
        const uintptr_t first = site > 0x8000000 ? site - 0x8000000 : vm_page_size;
        const uintptr_t last = site + 0x8000000 - vm_page_size;
        low = first > low ? first : low;
        high = last < high ? last : high;
    }
    if (low > high) {
        return 0;
    }
    /* Walk the free gaps in the common branch range, never overwriting another mapping. */
    for (mach_vm_address_t candidate = round_page(low); candidate <= high;) {
        mach_vm_address_t region = candidate;
        mach_vm_size_t size = 0;
        vm_region_basic_info_data_64_t info;
        mach_msg_type_number_t length = VM_REGION_BASIC_INFO_COUNT_64;
        mach_port_t object = MACH_PORT_NULL;
        const kern_return_t result = mach_vm_region(task, &region, &size, VM_REGION_BASIC_INFO_64,
                                                     (vm_region_info_t)&info, &length, &object);
        if (object != MACH_PORT_NULL) {
            mach_port_deallocate(task, object);
        }
        const mach_vm_address_t previous = candidate;
        if (result != KERN_SUCCESS || (region > candidate && region - candidate >= vm_page_size)) {
            page = candidate;
            if (fm24_arm64_reachable(image, hooks, count, page) &&
                mach_vm_allocate(task, &page, vm_page_size, VM_FLAGS_FIXED) == KERN_SUCCESS) {
                return page;
            }
            candidate += vm_page_size;
        } else {
            candidate = region + size;
        }
        if (candidate <= previous) {
            break;
        }
    }
    return 0;
}

typedef struct {
    mach_vm_address_t address;
    vm_prot_t protection, writable;
} Fm24Arm64Page;

static inline bool fm24_arm64_add_page(Fm24Arm64Page *pages, size_t *count,
                                      uintptr_t address, bool code) {
    address = trunc_page(address);
    for (size_t i = 0; i < *count; ++i) {
        if (pages[i].address == address) {
            return !!(pages[i].protection & VM_PROT_EXECUTE) == code;
        }
    }
    mach_vm_address_t region = address;
    mach_vm_size_t size = 0;
    vm_region_basic_info_data_64_t info;
    mach_msg_type_number_t length = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t object = MACH_PORT_NULL;
    const mach_port_t task = mach_task_self();
    const kern_return_t result = mach_vm_region(task, &region, &size, VM_REGION_BASIC_INFO_64,
                                                 (vm_region_info_t)&info, &length, &object);
    if (object != MACH_PORT_NULL) {
        mach_port_deallocate(task, object);
    }
    if (result != KERN_SUCCESS || region > address || !(info.protection & VM_PROT_READ) ||
        !!(info.protection & VM_PROT_EXECUTE) != code) {
        fputs("[FMPro] FM24 progression skipped: unexpected patch page protection\n", stderr);
        return false;
    }
    pages[(*count)++] = (Fm24Arm64Page){
        address, info.protection, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY,
    };
    return true;
}

static inline kern_return_t fm24_arm64_protect(Fm24Arm64Page page, vm_prot_t protection) {
    return mach_vm_protect(mach_task_self(), page.address, vm_page_size, false, protection);
}

/* Only called during construction, before the FM24 scheduler can enter the sites. */
static inline bool fm24_arm64_install(uintptr_t image, const Fm24Arm64Hook *hooks,
        size_t hook_count, const Fm24Arm64Slot *slots, size_t slot_count,
        const Fm24Arm64Guard *guards, size_t guard_count) {
    if (hook_count + slot_count > FM24_ARM64_MAX_SITES) {
        return false;
    }
    Fm24Arm64Page pages[FM24_ARM64_MAX_SITES];
    size_t page_count = 0;
    for (size_t i = 0; i < guard_count; ++i) {
        if (!fm24_arm64_guard(image, guards[i])) {
            return false;
        }
    }
    for (size_t i = 0; i < hook_count; ++i) {
        if (!fm24_arm64_guard(image, hooks[i].site) ||
            !fm24_arm64_add_page(pages, &page_count, image + hooks[i].site.offset, true)) {
            return false;
        }
    }
    for (size_t i = 0; i < slot_count; ++i) {
        if (*(const uintptr_t *)(image + slots[i].offset) != image + slots[i].original) {
            fprintf(stderr, "[FMPro] FM24 progression skipped: callback at 0x%x changed\n",
                    slots[i].offset);
            return false;
        }
        if (!fm24_arm64_add_page(pages, &page_count, image + slots[i].offset, false)) {
            return false;
        }
    }
    if (hook_count && !fm24_arm64_text_patch_allowed()) {
        fputs("[FMPro] FM24 progression skipped: code signing policy denies executable patches\n", stderr);
        return false;
    }

    const mach_port_t task = mach_task_self();
    mach_vm_address_t island = 0;
    uint32_t branches[FM24_ARM64_MAX_SITES];
    if (hook_count) {
        island = fm24_arm64_allocate_island(image, hooks, hook_count);
        if (!island) {
            fputs("[FMPro] FM24 progression skipped: no reachable ARM64 branch island\n", stderr);
            return false;
        }
        for (size_t i = 0; i < hook_count; ++i) {
            const uintptr_t site = image + hooks[i].site.offset;
            const uintptr_t entry = island + i * FM24_ARM64_ISLAND_STRIDE;
            uint32_t *stub = (uint32_t *)entry;
            stub[0] = UINT32_C(0x58000050); /* ldr x16, #8 */
            stub[1] = UINT32_C(0xd61f0200); /* br x16 */
            memcpy(stub + 2, &hooks[i].replacement, sizeof hooks[i].replacement);
            if (hooks[i].original) {
                stub[4] = hooks[i].site.word; /* PC-independent instruction only */
                fm24_arm64_branch(entry + 20, site + 4, false, &stub[5]);
            }
            fm24_arm64_branch(site, entry, hooks[i].link, &branches[i]);
        }
        sys_icache_invalidate((void *)island, vm_page_size);
        if (mach_vm_protect(task, island, vm_page_size, false,
                            VM_PROT_READ | VM_PROT_EXECUTE) != KERN_SUCCESS) {
            fputs("[FMPro] FM24 progression skipped: cannot make branch island executable\n", stderr);
            mach_vm_deallocate(task, island, vm_page_size);
            return false;
        }
    }

    /* Check the complete W^X transition before modifying any original instruction. */
    for (size_t i = 0; i < page_count; ++i) {
        if (fm24_arm64_protect(pages[i], pages[i].writable) != KERN_SUCCESS ||
            fm24_arm64_protect(pages[i], pages[i].protection) != KERN_SUCCESS) {
            fprintf(stderr, "[FMPro] FM24 progression skipped: page 0x%lx rejected W^X transition\n",
                    (unsigned long)(pages[i].address - image));
            if (island) {
                mach_vm_deallocate(task, island, vm_page_size);
            }
            return false;
        }
    }
    size_t writable = 0;
    while (writable < page_count &&
           fm24_arm64_protect(pages[writable], pages[writable].writable) == KERN_SUCCESS) {
        ++writable;
    }
    if (writable != page_count) {
        for (size_t i = 0; i < writable; ++i) {
            fm24_arm64_protect(pages[i], pages[i].protection);
        }
        if (island) {
            mach_vm_deallocate(task, island, vm_page_size);
        }
        fputs("[FMPro] FM24 progression skipped: could not open all patch pages\n", stderr);
        return false;
    }
    for (size_t i = 0; i < hook_count; ++i) {
        if (hooks[i].original) {
            *hooks[i].original = island + i * FM24_ARM64_ISLAND_STRIDE + 16;
        }
        uint32_t *site = (uint32_t *)(image + hooks[i].site.offset);
        *site = branches[i];
        sys_icache_invalidate(site, sizeof *site);
    }
    for (size_t i = 0; i < slot_count; ++i) {
        *(uintptr_t *)(image + slots[i].offset) = slots[i].replacement;
    }
    for (size_t i = 0; i < page_count; ++i) {
        const kern_return_t result = fm24_arm64_protect(pages[i], pages[i].protection);
        if (result != KERN_SUCCESS) {
            fprintf(stderr, "[FMPro] FM24 progression: page 0x%lx restore failed (%d)\n",
                    (unsigned long)(pages[i].address - image), result);
            return false;
        }
    }
    return true;
}
#else
/* ====================================================================== */
/* Windows x64 stubs: the ARM64 text-patch engine above is Darwin/ARM64-   */
/* specific (mach_vm, csops/SecTask entitlements, ARM64 branch encoding). */
/* The Windows RVAs for the progression/training sites are NOT yet         */
/* confirmed live, so this module is GATED OFF (FM24PRO_P2_TRAIN, default  */
/* off). These stubs keep it COMPILING and LINKING into FMProCore.dll with */
/* zero crash risk; they are never exercised while gated. The data         */
/* structs (Fm24Arm64Guard/Hook/Slot) and the contract table in            */
/* fm24_progression_sites.h remain portable. Plan: HARDENING.md §12.       */
/* ====================================================================== */
static inline bool fm24_arm64_text_patch_allowed(void) { return false; }
static inline bool fm24_arm64_branch(uintptr_t pc, uintptr_t target, bool link, uint32_t *word) {
    (void)pc; (void)target; (void)link; (void)word; return false;
}
static inline bool fm24_arm64_guard(uintptr_t image, Fm24Arm64Guard guard) {
    (void)image; (void)guard; return false;
}
static inline bool fm24_arm64_reachable(uintptr_t image, const Fm24Arm64Hook *hooks,
                                        size_t count, uintptr_t island) {
    (void)image; (void)hooks; (void)count; (void)island; return false;
}
typedef struct { uintptr_t address; DWORD protection, writable; } Fm24Arm64Page;
static inline bool fm24_arm64_add_page(Fm24Arm64Page *pages, size_t *count,
                                       uintptr_t address, bool code) {
    (void)pages; (void)count; (void)address; (void)code; return false;
}
static inline bool fm24_arm64_protect(Fm24Arm64Page page, DWORD protection) {
    (void)page; (void)protection; return false;
}
static inline uintptr_t fm24_arm64_allocate_island(uintptr_t image,
        const Fm24Arm64Hook *hooks, size_t count) {
    (void)image; (void)hooks; (void)count; return 0;
}
static inline bool fm24_arm64_install(uintptr_t image, const Fm24Arm64Hook *hooks,
        size_t hook_count, const Fm24Arm64Slot *slots, size_t slot_count,
        const Fm24Arm64Guard *guards, size_t guard_count) {
    (void)image; (void)hooks; (void)hook_count; (void)slots; (void)slot_count;
    (void)guards; (void)guard_count; return false;
}
#endif

#endif
