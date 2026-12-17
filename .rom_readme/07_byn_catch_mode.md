# BYN Catch Mode (အတိုချုပ်)

BYN Catch Mode သည် QGroundControl ဘက် (UI + controller) မှ စတင်ပေးသော custom action တစ်ခု ဖြစ်သည်။ PX4/APM firmware ထဲမှာ dedicated flight mode အဖြစ် အပြည့်အဝ မရှိသေးဘဲ (PX4 အတွက် reserved external slot placeholder) QGC က orbit command ပို့ပြီး လှည့်ပတ်မှုကို ကိုယ်တိုင် စောင့်ကြည့်ကာ ပြီးဆုံးပါက RTL ပြန်ခိုင်းသည်။

- **စတင်နိုင်သော အခြေအနေ**: active vehicle ရှိရမည်၊ vehicle ပျံနေ (flying) ရမည်၊ လက်ရှိ flight mode မှာ `Hold` သို့မဟုတ် `Loiter` ဖြစ်ရမည်။
- **လုပ်ဆောင်ချက်**: လက်ရှိ GPS position ကို center အဖြစ်ယူ၊ `MAV_CMD_DO_ORBIT` (DO_ORBIT) ကို radius **500m**, turns **5**, speed **1 m/s** ဖြင့် ပို့သည်။
- **ပြီးဆုံးမှု စစ်ဆေးပုံ**: PX4 v1.17 orbit task သည် turn count ဖြင့် အလိုအလျောက် မပြီးဆုံးနိုင်သောကြောင့် vehicle position/bearing ကို ကြည့်ပြီး center ပတ်လည် စုစုပေါင်း လှည့်မှုပမာဏ (degrees) ကိုတွက်သည်။ 5 turns ပြည့်သွားပါက `RTL` ပို့ပြီး cleanup လုပ်သည်။
- **Cancel/Failsafe**: orbit command reject, vehicle မပျံတော့ခြင်း, mode ပြောင်းခြင်း (Orbit/Hold/Loiter မဟုတ်တော့ခြင်း), active vehicle ပြောင်းခြင်း သို့မဟုတ် 10 မိနစ် failsafe timeout တွင် cancel/RTL fallback လုပ်သည်။

## Flow Diagram (Color Mermaid)

```mermaid
flowchart TD
    classDef ui fill:#1565C0,stroke:#0D47A1,color:#FFFFFF;
    classDef check fill:#F9A825,stroke:#F57F17,color:#000000;
    classDef run fill:#2E7D32,stroke:#1B5E20,color:#FFFFFF;
    classDef stop fill:#C62828,stroke:#8E0000,color:#FFFFFF;
    classDef done fill:#6A1B9A,stroke:#4A148C,color:#FFFFFF;

    A([User: Flight Mode menu မှ BYN Catch ရွေး]):::ui --> B{"canActivate?<br/>vehicle flying + Hold/Loiter"}:::check
    B -- No --> B1[Button disabled / မစတင်]:::stop
    B -- Yes --> C[လက်ရှိ position = center<br/>altitude/position validate]:::run
    C --> D["DO_ORBIT command ပို့<br/>radius=500m, turns=5, speed=1m/s"]:::run
    D --> E[Tracking စတင်<br/>10 min failsafe timer]:::run
    E --> F{Coordinate update}:::check
    F --> G{"center မှ distance<br/>radius အနီး ရောက်ပြီလား?"}:::check
    G -- No (transition) --> F
    G -- Yes --> H["Bearing delta စုဆောင်း<br/>turnsCompleted = deg/360"]:::run
    H --> I{"accumulated >= 5 turns?"}:::check
    I -- No --> F
    I -- Yes --> J["RTL command ပို့<br/>cleanup"]:::done

    E --> K{Cancel / Failsafe?}:::check
    K -- "command rejected / not flying<br/>mode changed / vehicle changed" --> L[Cancel + cleanup]:::stop
    K -- 10 min timeout --> M[RTL fallback + cleanup]:::stop
```

## အဓိက အချက်များ

| အချက် | တန်ဖိုး/အပြုအမူ |
|---|---|
| Default radius | 500 m |
| Default turns | 5 |
| Default speed | 1 m/s |
| Orbit command | `Vehicle::guidedModeOrbit()` → MAV_CMD_DO_ORBIT |
| Turn counting | center azimuth delta ကို စုစုပေါင်းပြီး 360° = 1 turn |
| Completion | 5 turns ပြည့်လျှင် RTL |
| Failsafe | 10 minutes timeout (normal completion မဟုတ်၊ fallback) |
