#ifndef IRX_DEVICE_RULES_H
#define IRX_DEVICE_RULES_H
// Fictional demolition game objective. All authoritative clocks are game milliseconds.
enum { DEVICE_IDLE, DEVICE_PLANT, DEVICE_ARMED, DEVICE_DISARM, DEVICE_DEFUSED, DEVICE_BURST };
enum { DEVICE_PLANT_MS=2500, DEVICE_DISARM_MS=5000, DEVICE_TIMER_MS=35000, DEVICE_HOLD_GRACE=650, DEVICE_ZONE=6, DEVICE_NEAR=3 };
struct DeviceRound
{
    int phase, actor, life, site, started, held, deadline;
    DeviceRound() { reset(); }
    void reset() { phase=DEVICE_IDLE; actor=life=site=-1; started=held=deadline=0; }
    bool busy() const { return phase==DEVICE_PLANT || phase==DEVICE_DISARM; }
    bool armed() const { return phase==DEVICE_ARMED || phase==DEVICE_DISARM; }
    void cancel()
    {
        if(phase==DEVICE_PLANT) { phase=DEVICE_IDLE; site=-1; }
        else if(phase==DEVICE_DISARM) phase=DEVICE_ARMED;
        actor=life=-1; started=held=0;
    }
    bool use(int now,int cn,int ls,int team,int zone)
    {
        if(busy())
        {
            if(cn!=actor || ls!=life || zone!=site) return false;
            held=now; return true;
        }
        if((phase==DEVICE_IDLE && team==0 && zone>=0 && zone<2) ||
           (phase==DEVICE_ARMED && team==1 && zone==site))
        {
            phase=phase==DEVICE_IDLE?DEVICE_PLANT:DEVICE_DISARM;
            site=zone; actor=cn; life=ls; started=held=now; return true;
        }
        return false;
    }
    int progress(int now) const
    {
        if(!busy()) return 0;
        int ms=now-started, duration=phase==DEVICE_PLANT?DEVICE_PLANT_MS:DEVICE_DISARM_MS;
        return ms<=0?0:ms>=duration?1000:ms*1000/duration;
    }
    int remaining(int now) const { return armed() && deadline>now?deadline-now:0; }
    void tick(int now,bool valid)
    {
        // Expiry wins ties; release, death or departure interrupts the action.
        if(armed() && now>=deadline) { phase=DEVICE_BURST; actor=life=-1; return; }
        if(!busy()) return;
        if(!valid || now-held>DEVICE_HOLD_GRACE) { cancel(); return; }
        if(progress(now)<1000) return;
        if(phase==DEVICE_PLANT) { phase=DEVICE_ARMED; deadline=now+DEVICE_TIMER_MS; }
        else phase=DEVICE_DEFUSED;
        actor=life=-1;
    }
    int winner(int remainingRound,int red,int blue) const
    {
        if(phase==DEVICE_BURST) return 0;
        if(phase==DEVICE_DEFUSED) return 1;
        if(armed()) return blue<=0?0:-2;
        if(red<=0 && blue<=0) return -1;
        if(blue<=0) return 0;
        if(red<=0 || remainingRound<=0) return 1;
        return -2;
    }
};
#endif
