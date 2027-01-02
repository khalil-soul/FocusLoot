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
        vise_status_t pollResult=VISE_OK,destroyResult=VISE_OK,openResult=VISE_OK;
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
        if (row==3 && h.pollResult!=VISE_OK) return h.pollResult;
        *value=h.values[row-1];
        return VISE_OK;
    };
    u.settings_page_open=[](void* ctx,uint32_t) {
        auto& h=*static_cast<Mock*>(ctx);
        ++h.opens;
        return h.openResult;
    };
    u.settings_page_destroy=[](void* ctx,uint32_t) {
        auto& h=*static_cast<Mock*>(ctx);
        ++h.destroys;
        return h.destroyResult;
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
    mock.pollResult=VISE_ERR_UNAVAILABLE;
    mock.close(&m,2);
    CHECK(m.collecting && mock.polls==15);
    mock.pollResult=VISE_OK;
    CHECK(!m.retryPending());
    CHECK(mock.polls==25 && mock.destroys==2 && m.values[4]==1 && m.dirty==18);

    // Missing row 3 must not discard edits on either side or replace its value with zero.
    m.dirty=0;
    m.select(&m,{});
    mock.values[1]=80;
    mock.values[2]=0;
    mock.values[4]=0;
    mock.pollResult=VISE_ERR_NOT_FOUND;
    mock.close(&m,3);
    CHECK(!m.page && !m.collecting && !m.cleanup && m.dirty==18);
    CHECK(m.warning==VISE_ERR_NOT_FOUND && !m.retryPending());
    CHECK(m.values[1]==80 && m.values[2]==1 && m.values[4]==0);
    mock.pollResult=VISE_OK;
    m.select(&m,{});
    CHECK(m.page==4 && mock.values[1]==80);
    mock.destroyResult=VISE_ERR_NOT_FOUND;
    mock.values[1]=85;
    mock.close(&m,4);
    CHECK(!m.page && !m.cleanup && m.values[1]==85 && m.dirty==18);
    CHECK(!m.retryPending());
    m.select(&m,{});
    CHECK(m.page==5 && mock.values[1]==85);
    // A previously accepted open can lose its ID before the player retries it.
    mock.openResult=VISE_ERR_NOT_FOUND;
    m.select(&m,{});
    CHECK(!m.page && !m.cleanup);
    mock.openResult=mock.destroyResult=VISE_OK;
    m.select(&m,{});
    CHECK(m.page==6 && mock.values[1]==85);
    mock.destroyResult=VISE_ERR_UNAVAILABLE;
    mock.close(&m,6);
    CHECK(m.cleanup && m.page==6);
    const auto polls=mock.polls;
    mock.destroyResult=VISE_OK;
    CHECK(!m.retryPending());
    CHECK(!m.page && !m.cleanup && mock.polls==polls);
    // Even when the host stays unavailable, keep the readable edits and stop polling.
    m.select(&m,{});
    mock.values[1]=90;
    mock.pollResult=VISE_ERR_UNAVAILABLE;
    mock.close(&m,7);
    for (int i=0;i<10 && m.retryPending();++i) {}
    CHECK(!m.collecting && !m.page && m.values[1]==90 && m.values[2]==1);
    m.select(&m,{});
    CHECK(m.page==8 && mock.values[1]==90);
    mock.pollResult=VISE_OK;
    mock.destroyResult=VISE_ERR_UNAVAILABLE;
    const auto before=mock.destroys;
    mock.close(&m,8);
    for (int i=0;i<100;++i) m.retryPending();
    CHECK(m.cleanup && mock.destroys==before+1+VisePage::maxRetries && m.dirty==18);
    mock.destroyResult=VISE_ERR_NOT_FOUND;
    m.select(&m,{});
    CHECK(!m.cleanup && m.page==9 && mock.values[1]==90);
    m.stop();
    CHECK(!mock.close);
    std::puts("PASS VISE controls, paused edits, stale IDs, bounded retries, reopen and shutdown");
}
