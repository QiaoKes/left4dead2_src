// SPDX-License-Identifier: GPL-3.0-only
#pragma once

namespace combat_hud {
struct KillTotals {
    int common=0, special=0, boss=0;
};

struct KillStats {
    int common=0,special=0,tanks=0,witches=0;
    KillTotals Classify(int witchEvents) const {
        // PlayerReport records non-player victims as ZOMBIE_NORMAL.
        // Only move counts not accounted for by a dedicated Witch field.
        int excess=witchEvents>witches ? witchEvents-witches : 0;
        int transfer=excess<common ? excess : common;
        return {common-transfer,special,tanks+witches+transfer};
    }
    bool Empty() const { return !(common || special || tanks || witches); }
};

// A mission snapshot normally contains only completed chapters. The end of
// a map or finale refreshes it with a report that includes the current map.
class CampaignKills {
    KillStats baseline;
    bool haveBase=false;
    static int Greater(int a,int b){ return a>b?a:b; }
public:
    void Restart(){ baseline={}; haveBase=false; }
    KillTotals Read(KillStats mission,KillStats chapter,int pastWitches,int currentWitches,bool ending){
        if(!ending && (!haveBase || chapter.Empty())){
            baseline=mission;
            haveBase=true;
        }
        KillTotals here=chapter.Classify(currentWitches);
        if(!haveBase){
            // First shown during the transition. The mission report could be
            // either pre- or post-commit. Never sum overlapping snapshots.
            KillTotals report=mission.Classify(pastWitches+currentWitches);
            return {Greater(report.common,here.common),Greater(report.special,here.special),Greater(report.boss,here.boss)};
        }
        KillTotals past=baseline.Classify(pastWitches);
        return {past.common+here.common,past.special+here.special,past.boss+here.boss};
    }
};
}
