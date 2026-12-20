# $\color{#00c853}{\text{Catchy Android (System Overview)}}$

Android device (operator/ground) နှင့် Catchy drone (net interception) အကြား MAVLink telemetry link ဖြင့် ချိတ်ဆက် အလုပ်လုပ်ပုံ အကျဉ်းချုပ်။

```mermaid
flowchart LR
    subgraph ANDROID["Android Device (Operator / Ground)"]
        direction TB
        IMU["Android IMU<br/>(Orientation / Aiming Bias)"]
        AIM["Aiming & Bias Calculator<br/>(Filter + Rate Limit)"]
        QGC["Android QGroundControl<br/>(Telemetry / Map / Command)"]
        IMU --> AIM --> QGC
    end

    subgraph LINK["Telemetry / MAVLink Link"]
        direction TB
        TEL["Radio / Wi-Fi / UDP<br/>MAVLink Stream"]
    end

    subgraph DRONE["Catchy Drone (Net Interception)"]
        direction TB
        CAM["Upward Camera<br/>(Target Detection / Offset)"]
        COMP["Companion / Guidance<br/>(Frame Transform + Close Track)"]
        FC["Flight Controller<br/>(PX4 / ArduPilot + EKF)"]
        NET["Net Capture & Motors<br/>(Approach / Intercept)"]
        CAM --> COMP --> FC
        FC --> NET
        COMP -.->|"Close-Range Priority"| NET
    end

    QGC <==>|"Target Setpoint & Mission"| TEL
    TEL <==>|"Vehicle Pose / Status"| FC
    QGC -.->|"Operator Cue / Monitoring"| COMP

    classDef androidStyle fill:#1b3b5a,stroke:#4da6ff,stroke-width:2px,color:#ffffff;
    classDef linkStyle fill:#2d2a4a,stroke:#a78bfa,stroke-width:2px,color:#ffffff;
    classDef camStyle fill:#164e3b,stroke:#34d399,stroke-width:2px,color:#ffffff;
    classDef fcStyle fill:#5c2d16,stroke:#fb923c,stroke-width:2px,color:#ffffff;
    classDef netStyle fill:#5b1a2a,stroke:#fb7185,stroke-width:2px,color:#ffffff;

    class IMU,AIM,QGC androidStyle;
    class TEL linkStyle;
    class CAM,COMP camStyle;
    class FC fcStyle;
    class NET netStyle;
```
