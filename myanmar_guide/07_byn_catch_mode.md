# BYN Catch Mode (အတိုချုပ်)

BYN Catch Mode သည် QGroundControl ဘက် (UI + controller) မှ စတင်ပေးသော custom action တစ်ခု ဖြစ်သည်။ PX4/APM firmware ထဲမှာ dedicated flight mode အဖြစ် အပြည့်အဝ မရှိသေးဘဲ (PX4 အတွက် reserved external slot placeholder) QGC က orbit command ပို့ပြီး လှည့်ပတ်မှုကို ကိုယ်တိုင် စောင့်ကြည့်ကာ ပြီးဆုံးပါက RTL ပြန်ခိုင်းသည်။

- **စတင်နိုင်သော အခြေအနေ**: active vehicle ရှိရမည်၊ vehicle ပျံနေ (flying) ရမည်။ တခြား flight mode (ဥပမာ Position/Stabilize/Loiter တွင်ပင်) flying ဖြစ်နေလျှင် BYN Catch ကို start လုပ်နိုင်သည်။
- **Confirmation Dialog**: BYN Catch မ run မီ `BynCatchConfirmDialog` ဖွင့်ပြီး Orbit Radius (m) default **200**, Turns default **1**, Failsafe Timeout (min) default **10** တို့ကို user က ထည့်သွင်းနိုင်သည်။ **Confirm** နှိပ်မှသာ BYN Catch စတင်သည်။ Cancel နှိပ်လျှင် ဘာမှမလုပ်ပါ။ Orbit speed ကို 1 m/s အဖြစ် ပုံသေထားသည်။ ခန့်မှန်းလှည့်ချိန် (2π × radius × turns / speed) သည် failsafe timeout ထက်ကျော်လွန်ပါက failsafe က turns မပြည့်မီ RTL ပြန်ခိုင်းနိုင်ကြောင်း dialog အောက်ပိုင်းတွင် warning ပြထားသည်။
- **လုပ်ဆောင်ချက်**: လက်ရှိ GPS position ကို center အဖြစ်ယူ၊ `MAV_CMD_DO_ORBIT` (DO_ORBIT) ကို confirm လုပ်ထားသော radius နှင့် turns (speed 1 m/s) ဖြင့် ပို့သည်။
- **ပြီးဆုံးမှု စစ်ဆေးပုံ**: PX4 v1.17 orbit task သည် turn count ဖြင့် အလိုအလျောက် မပြီးဆုံးနိုင်သောကြောင့် vehicle position/bearing ကို ကြည့်ပြီး center ပတ်လည် စုစုပေါင်း လှည့်မှုပမာဏ (degrees) ကိုတွက်သည်။ 1 turn ပြည့်သွားပါက `RTL` (vehicle က Smart RTL ကိုပံ့ပိုးပါက Smart RTL) ပို့ပြီး cleanup လုပ်သည်။
- **Cancel/Failsafe**: orbit command reject, vehicle မပျံတော့ခြင်း, active vehicle ပြောင်းခြင်း သို့မဟုတ် 10 မိနစ် failsafe timeout တွင် cancel/RTL fallback လုပ်သည်။

## Flow Diagram (Color Mermaid)

```mermaid
flowchart TD
    classDef ui fill:#1565C0,stroke:#0D47A1,color:#FFFFFF;
    classDef check fill:#F9A825,stroke:#F57F17,color:#000000;
    classDef run fill:#2E7D32,stroke:#1B5E20,color:#FFFFFF;
    classDef stop fill:#C62828,stroke:#8E0000,color:#FFFFFF;
    classDef done fill:#6A1B9A,stroke:#4A148C,color:#FFFFFF;

    A([User: Flight Mode menu မှ BYN Catch ရွေး]):::ui --> B{canActivate?\nvehicle active + flying}:::check
    B -- No --> B1[Button disabled / မစတင်]:::stop
    B -- Yes --> B2[Confirm Dialog\nradius=200m, turns=1, failsafe=10min]:::ui
    B2 -- Cancel --> B1
    B2 -- Confirm --> C[လက်ရှိ position = center\naltitude/position validate]:::run
    C --> D[DO_ORBIT command ပို့\nconfirmed radius/turns/speed]:::run
    D --> E[Tracking စတင်\n10 min failsafe timer]:::run
    E --> F{Coordinate update}:::check
    F --> G{center မှ distance\nradius အနီး ရောက်ပြီလား?}:::check
    G -- No (transition) --> F
    G -- Yes --> H[Bearing delta စုဆောင်း\nturnsCompleted = deg/360]:::run
    H --> I{"accumulated >= 1 turn?"}:::check
    I -- No --> F
    I -- Yes --> J[RTL command ပို့\n(Smart RTL if supported)\ncleanup]:::done

    E --> K{Cancel / Failsafe?}:::check
    K -- command rejected / not flying\nactive vehicle changed --> L[Cancel + cleanup]:::stop
    K -- 10 min timeout --> M[RTL fallback + cleanup]:::stop
```

## အဓိက အချက်များ

| အချက် | တန်ဖိုး/အပြုအမူ |
|---|---|
| Default radius | 200 m |
| Default turns | 1 |
| Default speed | 1 m/s |
| Orbit command | `Vehicle::guidedModeOrbit()` → MAV_CMD_DO_ORBIT |
| Turn counting | center azimuth delta ကို စုစုပေါင်းပြီး 360° = 1 turn |
| Completion | 1 turn ပြည့်လျှင် RTL (Smart RTL support ရှိလျှင် Smart RTL) |
| Failsafe | default 10 minutes timeout (dialog မှ ပြောင်းနိုင်၊ normal completion မဟုတ်၊ fallback) |
