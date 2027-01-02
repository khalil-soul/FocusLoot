#pragma once
#include "Controls.h"
#include <vise/game_ui.hpp>
#include <mutex>

namespace nativefocus {
struct VisePage {
    vise_gameui_api_v1 ui{};
    std::mutex mutex;
    Values values{};
    bool chinese=false,opening=false,collecting=false,cleanup=false;
    uint32_t page=0,watched=0,dirty=0;
    std::array<uint32_t,std::size(controls)> rows{};
    static constexpr unsigned maxRetries=3;
    unsigned readRetries=0,destroyRetries=0;
    vise_status_t warning=VISE_OK;

    bool supported() const {
        return ui.version==VISE_GAMEUI_API_VERSION && ui.available &&
            ui.size>=offsetof(vise_gameui_api_v1,on_settings_page_closed)+sizeof(ui.on_settings_page_closed) &&
            ui.on_settings_page_closed && ui.settings_page_create && ui.settings_page_destroy &&
            ui.settings_page_tab_add && ui.settings_page_section_add && ui.settings_page_row_add &&
            ui.settings_page_row_poll && ui.settings_page_open;
    }
    bool build() {
        auto ctx=ui.ctx;
        uint32_t tab=0,section=0;
        if (ui.settings_page_create(ctx,"FocusLoot",&page)!=VISE_OK ||
            ui.settings_page_tab_add(ctx,page,chinese?"专注拾取":"FocusLoot",&tab)!=VISE_OK) return false;
        for (size_t i=0;i<rows.size();++i) {
            const auto& c=controls[i];
            const char* heading=nullptr;
            if (c.row==Menu::Enable) heading=chinese?"专注模式":"Focus Mode";
            if (c.row==Menu::Markers) heading=chinese?"屏幕标记":"HUD markers";
            if (c.row==Menu::Cash) heading=chinese?"物品类别":"Loot categories";
            if (heading && ui.settings_page_section_add(ctx,tab,heading,&section)!=VISE_OK) return false;

            const auto& text=Menu::copy[c.row];
            vise_gameui_settings_row_desc_v1 d{};
            d.size=sizeof(d);
            d.label=chinese?text.zh:text.en;
            d.help=chinese?text.helpZh:text.helpEn;
            d.kind=c.high==1?VISE_SETTINGS_ROW_BOOL:VISE_SETTINGS_ROW_INT;
            d.int_min=c.low;
            d.int_max=c.high;
            d.int_step=1;
            d.int_default=c.factory;
            d.int_value=values[i];
            if (c.row==Menu::Shape) {
                static const char* const en[]={"Brackets","Diamond"};
                static const char* const zh[]={"四角框","菱形"};
                d.kind=VISE_SETTINGS_ROW_LIST;
                d.options=chinese?zh:en;
                d.option_count=2;
            }
            if (ui.settings_page_row_add(ctx,section,&d,&rows[i])!=VISE_OK) return false;
        }
        return true;
    }
    void forgetPage() {
        // Keep watched for shutdown, and keep pending values across visits.
        page=0;
        rows={};
        collecting=cleanup=false;
        readRetries=destroyRetries=0;
    }
    void release() {
        const auto rc=page ? ui.settings_page_destroy(ui.ctx,page) : VISE_OK;
        if (rc==VISE_OK || rc==VISE_ERR_NOT_FOUND) {
            if (rc!=VISE_OK) warning=rc;
            forgetPage();
            return;
        }
        // Don't orphan a possibly live page. After the automatic retries,
        // retry on the next selection or at shutdown, not on every tick.
        cleanup=true;
        if (destroyRetries==maxRetries) warning=rc;
    }
    void collect() {
        collecting=true;
        for (size_t i=0;i<rows.size();++i) {
            if (!rows[i]) continue;
            int32_t value=0,changed=0;
            float unused=0;
            const auto rc=ui.settings_page_row_poll(ui.ctx,rows[i],&value,&unused,&changed);
            if (rc!=VISE_OK) {
                if ((rc==VISE_ERR_UNAVAILABLE || rc==VISE_ERR_INTERNAL ||
                     rc==VISE_ERR_OUT_OF_MEMORY) && readRetries<maxRetries) {
                    ++readRetries;
                    return;
                }
                // Stale row IDs cannot recover. Preserve the last known value
                // and still collect edits from every other readable row.
                warning=rc;
                rows[i]=0;
                continue;
            }
            rows[i]=0;
            if (value!=values[i]) {
                values[i]=value;
                dirty|=1u<<i;
            }
        }
        collecting=false;
        release();
    }
    bool retryPending() {
        if (collecting) collect();
        else if (cleanup && destroyRetries<maxRetries) {
            ++destroyRetries;
            release();
        }
        return collecting || (cleanup && destroyRetries<maxRetries);
    }
    static void VISE_CALL closed(void* user,uint32_t id) {
        auto& m=*static_cast<VisePage*>(user);
        std::lock_guard lock(m.mutex);
        if (id && id==m.page && !m.collecting && !m.cleanup) m.collect();
    }
    static int32_t VISE_CALL select(void* user,vise_handle_t) {
        auto& m=*static_cast<VisePage*>(user);
        std::unique_lock lock(m.mutex);
        if (m.opening || m.collecting) return 1;
        if (m.cleanup) {
            m.release();
            if (m.cleanup) return 1;
        }
        const bool fresh=!m.page;
        if (fresh && !m.build()) { m.release(); return 1; }
        m.opening=true;
        const auto id=m.page;
        // An accepted open can fail to display. Retry that page on the next selection.
        if (fresh) {
            lock.unlock();
            auto rc=m.ui.on_settings_page_closed(m.ui.ctx,id,closed,&m);
            lock.lock();
            if (rc!=VISE_OK) {
                m.opening=false;
                m.release();
                return 1;
            }
            m.watched=id;
        }
        lock.unlock();
        const auto rc=m.ui.settings_page_open(m.ui.ctx,id);
        lock.lock();
        m.opening=false;
        if (rc!=VISE_OK && id==m.page) {
            if (rc==VISE_ERR_NOT_FOUND) {
                m.warning=rc;
                m.forgetPage();
            } else if (fresh) m.release();
        }
        return 1;
    }
    void stop() {
        uint32_t id;
        {
            std::lock_guard lock(mutex);
            id=watched;
        }
        // Drain callbacks even when the most recent page has already been destroyed.
        if (id) ui.on_settings_page_closed(ui.ctx,id,nullptr,nullptr);
        std::lock_guard lock(mutex);
        release();
    }
};
} // namespace nativefocus
