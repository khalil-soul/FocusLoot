#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "VisePage.h"

namespace {
using namespace nativefocus;
const vise_host_api_v1* host=nullptr;
vise_handle_t entry{},ticker{};
VisePage menu;
ULONGLONG retry=0,refresh=0;
bool saveWarning=false;

vise_str_view_t view(const char* s) { return {s,std::strlen(s)}; }

// Acquire a temporary reference so a ViceHook reload cannot invalidate the export.
int sync(Values& values,bool& chinese,uint32_t edits) {
    HMODULE mod=nullptr;
    if (!GetModuleHandleExW(0,L"FocusLoot.asi",&mod)) return false;
    auto fn=reinterpret_cast<Sync>(GetProcAddress(mod,"focusloot_settings_v1"));
    int ok=fn ? fn(values.data(),uint32_t(values.size()),&chinese,edits) : 0;
    FreeLibrary(mod);
    return ok;
}
void VISE_CALL tick(void*,double) {
    const auto now=GetTickCount64();
    if (now<retry) return;
    if (!entry.id) {
        retry=now+2000;
        auto core=GetModuleHandleW(L"vise_core.dll");
        using Get=int(VISE_CALL*)(void*,uint32_t);
        auto get=core?reinterpret_cast<Get>(GetProcAddress(core,"vise_core_get_gameui_api")):nullptr;
        menu.ui={};
        if (!get || !get(&menu.ui,sizeof(menu.ui)) || !menu.supported() ||
            !sync(menu.values,menu.chinese,0)) return;
        vise_pause_entry_desc_v1 desc{};
        desc.size=sizeof(desc);
        desc.label=view("FocusLoot");
        desc.on_select=VisePage::select;
        desc.user=&menu;
        if (host->register_pause_entry(host->ctx,&desc,&entry)!=VISE_OK) return;
        retry=0;
        refresh=now+1000;
        host->log(host->ctx,VISE_LOG_INFO,view("[FocusLoot] VISE settings ready"));
    }
    Values batch;
    uint32_t edits;
    vise_status_t warning;
    {
        std::lock_guard lock(menu.mutex);
        if (menu.opening) return;
        if (menu.retryPending()) retry=now+1000;
        if (menu.collecting) return;
        // Cleanup can be retried independently once all readable edits are in memory.
        if (!menu.dirty && menu.warning==VISE_OK && (menu.page || now<refresh)) return;
        warning=menu.warning;
        menu.warning=VISE_OK;
        batch=menu.values;
        edits=menu.dirty;
        menu.dirty=0;
    }
    if (warning!=VISE_OK) {
        char line[128];
        std::snprintf(line,sizeof(line),"[FocusLoot] VISE settings page error: %s. Retaining readable edits.",
                      vise_status_name(warning));
        host->log(host->ctx,VISE_LOG_WARN,view(line));
    }
    bool chinese=false;
    const int result=sync(batch,chinese,edits);
    refresh=now+1000;
    if (result<0 && !saveWarning)
        host->log(host->ctx,VISE_LOG_WARN,view("[FocusLoot] INI write failed, retrying"));
    saveWarning=result<0;
    std::lock_guard lock(menu.mutex);
    if (result<=0) {
        menu.dirty|=result<0 ? uint32_t(-result) : edits;
        retry=now+1000;
    }
    // A ViceHook reload can change defaults without reloading this companion.
    // Never change a visible page's baseline or overwrite newer pending edits.
    if (result && !menu.page) {
        menu.chinese=chinese;
        for (size_t i=0;i<batch.size();++i)
            if (!(menu.dirty & (1u<<i))) menu.values[i]=batch[i];
    }
}
} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* h,vise_plugin_info_v1* info) {
    if (!info || !vise_host_compatible(h) || !h->register_tick || !h->unregister_tick ||
        !h->register_pause_entry || !h->unregister_pause_entry || !h->log) return VISE_ERR_ABI_MISMATCH;
    *info={sizeof(*info),VISE_ABI_MAJOR,VISE_ABI_MINOR,view("FocusLoot.VISE"),view("3.2.0"),view("FocusLoot")};
    host=h;
    return h->register_tick(h->ctx,tick,nullptr,&ticker);
}
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* h) {
    if (entry.id) h->unregister_pause_entry(h->ctx,entry);
    h->unregister_tick(h->ctx,ticker);
    menu.stop();
}
