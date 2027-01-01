#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "VisePage.h"
#include <cstdlib>
using namespace nativefocus;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d\n",__LINE__); std::exit(1); } } while(false)

int main() {
    struct Mock {
        Values values{};
        uint32_t pages=0,rows=0,opens=0,watches=0,destroys=0,polls=0;
        bool fail=false;
        vise_gameui_settings_page_closed_fn close=nullptr;
    } mock;
    VisePage m;
    auto& u=m.ui;
    u.ctx=&mock;
    u.version=VISE_GAMEUI_API_VERSION;
    u.size=sizeof(u);
    u.available=1;
    u.settings_page_create=[](void* ctx,const char*,uint32_t* id) {
        auto& h=*static_cast<Mock*>(ctx);
        h.rows=0;
        *id=++h.pages;
        return VISE_OK;
    };
    u.settings_page_section_add=u.settings_page_tab_add=[](void*,uint32_t,const char*,uint32_t* id) {
        *id=1;
        return VISE_OK;
    };
    u.settings_page_row_add=[](void* ctx,uint32_t,const vise_gameui_settings_row_desc_v1* d,uint32_t* id) {
        auto& h=*static_cast<Mock*>(ctx);
        CHECK(h.rows<h.values.size() && d->int_default==controls[h.rows].factory);
        CHECK(d->int_value>=d->int_min && d->int_value<=d->int_max);
        if (h.rows==4) CHECK(d->kind==VISE_SETTINGS_ROW_LIST && d->option_count==2);
        h.values[h.rows]=d->int_value;
        *id=++h.rows;
        return VISE_OK;
    };
    u.settings_page_row_poll=[](void* ctx,uint32_t row,int32_t* value,float*,int32_t*) {
        auto& h=*static_cast<Mock*>(ctx);
        ++h.polls;
        if (row==3 && h.fail) return VISE_ERR_UNAVAILABLE;
        *value=h.values[row-1];
        return VISE_OK;
    };
    u.settings_page_open=[](void* ctx,uint32_t) {
        ++static_cast<Mock*>(ctx)->opens;
        return VISE_OK;
    };
    u.settings_page_destroy=[](void* ctx,uint32_t) {
        ++static_cast<Mock*>(ctx)->destroys;
        return VISE_OK;
    };
    CHECK(!m.supported());
    u.on_settings_page_closed=[](void* ctx,uint32_t,vise_gameui_settings_page_closed_fn cb,void*) {
        auto& h=*static_cast<Mock*>(ctx);
        h.close=cb;
        if (cb) ++h.watches;
        return VISE_OK;
    };
    CHECK(m.supported());
    for (size_t i=0;i<m.values.size();++i) m.values[i]=controls[i].factory;
    m.select(&m,{});
    m.select(&m,{});
    CHECK(mock.opens==2 && mock.pages==1 && mock.watches==1 && mock.rows==12);
    mock.values[1]=75;
    mock.close(&m,1);
    CHECK(!m.page && mock.destroys==1 && mock.polls==12);
    m.select(&m,{});
    CHECK(mock.values[1]==75);
    mock.close(&m,1);
    CHECK(m.page==2);
    mock.values[4]=1;
    mock.fail=true;
    mock.close(&m,2);
    CHECK(m.collecting && mock.polls==15);
    mock.fail=false;
    m.collect();
    CHECK(mock.polls==25 && mock.destroys==2 && m.values[4]==1 && m.dirty==18);
    m.stop();
    CHECK(!mock.close);
    std::puts("PASS VISE controls, open retry, paused edits, stale close, read retry and shutdown");
}
