# ESP32-WROOM-32 台架固件

## 先接线，再给电

以下为设计引脚，尚未在样机上验证。按 GPIO 编号接线，先断开 USB 和动力电源。

|模块端子|连接|说明|
|---|---|---|
|TB6612FNG VCC / GND|3V3 / 公共地|逻辑电源|
|VM|受保护动力正极|按电机额定电压和驱动工作范围选取|
|PWMA / AIN1 / AIN2|25 / 26 / 27|AO1、AO2 接左轮|
|PWMB / BIN1 / BIN2|33 / 18 / 19|BO1、BO2 接右轮|
|STBY|23，外接 10 kΩ 下拉|不能硬接 VCC，检查模块已有上拉|
|MOSFET IN|32，外接 10 kΩ 下拉|仅限 3.3 V 高有效、可用 15 kHz PWM、带续流保护的驱动|
|MOSFET VIN± / OUT±|受保护动力电源 / 滚刷两端|按所购模块端子定义核对|
|动力开关联动常闭无源辅助触点|13 与 GND 之间|正常闭合，断电动作时开路。不得引入动力电压|
|预留|34、35 边缘输入，21、22 I²C|未启用|

    USB → ESP32 → 3V3 → TB6612 VCC
    动力正极 → 保险丝 → 自锁式实体断电开关 ┬→ VM
                                          └→ 滚刷驱动 VIN+
    动力负极 ── TB6612 GND ── MOSFET GND ── ESP32 GND

大电流回路直接回电源，避免流经 ESP32。先核对三台电机额定电压、堵转电流、模块散热和开关直流额定值，规格未知时不要接动力。USB 独立供电。实体开关直接切断两路动力，辅助触点只用于反馈。保留机械挡边和保护绳。待机后仍会滑行。禁止在屋顶或无保护倾斜板上试车。

参考 [TB6612FNG 数据手册](https://toshiba.semicon-storage.com/info/TB6612FNG_datasheet_en_20141001.pdf?did=10660&prodName=TB6612FNG) 和 [ESP32 引脚](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html)。

## 编译和烧录

需要完整仓库。PlatformIO espressif32 6.9.0、Arduino-ESP32 2.0.17、esp32dev，使用框架自带的 WiFi、WebServer、LEDC。Python 3.11 环境中从仓库根目录执行，COM5 替换为实际串口。

```sh
python -m pip install platformio==6.1.18
python -m platformio run -d firmware
python -m platformio device list
python -m platformio run -d firmware -t upload --upload-port COM5
python -m platformio device monitor -p COM5 -b 115200
```

embed.py 将主平台和实验页压缩嵌入，改网页后须重新构建和烧录。打开串口监视器按 EN，读取本次随机密码，手机连接 GreenPV-Lab，保持连接无互联网的局域网，浏览器打开 http://192.168.4.1/ 。仅限单个受信终端、单一标签页。不要做互联网端口映射。密码重启后变化，页面锁定仅为演示，不能承担身份认证。

## HTTP 合约

- GET /api/status 返回 JSON。protocol 为 greenpv/1，nonce 为一次性口令，另有 ok、locked、moving、aux、reason、run、startMs、elapsedMs。run 是本次上电随机标识加运行序号，后缀 -0 表示还未运行。两个时间为开机相对起点及固件输出时长，单位 ms。moving 只表示 PWM 输出命令。
- POST /api/command 使用 application/x-www-form-urlencoded。op 支持 reset、forward、reverse、left（仅右轮）、right（仅左轮）、brush、stop。点动须带 pwm 整数 1 至 128，8 位 15 kHz。除 stop 外需将最新 nonce 放入 X-GreenPV 请求头，2 秒内使用。新状态读取会更换口令。200 表示软件回执，409 表示拒绝并锁定。不得由回执推断电机已转动。
- 启动锁定。复位仅解锁。单次点动目标上限 500 ms，安全任务每 10 ms 检查，实际截止延迟须上板实测。无续动或自动重发。再次动作前留 350 ms，且人工确认完全停止。辅助触点断开或热点失去终端时锁定。浏览器关闭不一定立即断开 Wi-Fi，依靠短时截止和实体保护。
- 状态只保留最近一次运行，未实现持久化采集。将编号和原始证据文件名写入台账。没有测速、电流、距离、边缘检测、自动清扫或闭环控制。滚刷与车轮分开点动，不能用这版固件声称已完成整机联动清扫。

## 分步验收

1. 断动力、拔电机，仅 USB 上电。用万用表或逻辑分析仪检查 STBY 和滚刷默认低，读取状态为锁定。若高电平先查模块上拉、接地和触发极性。
2. 检查实体开关切断两支路、辅助触点开路时不能解锁。闭合辅助触点，读取、复位，然后分别点动。测引脚波形、截止时间及重新上电无自动恢复。复位失败检查 GPIO13、间隔和是否有其他页面刷新 nonce。
3. 断电后单独接一个驱动和架空电机，限流供电。核对左右轮方向、停机和无异常发热，方向反时断电调换对应电机线。不能起转先查供电、负载、STBY 和限流，不要持续堵转。再分别验证另一轮和滚刷。
4. 用逻辑分析仪记录点动中断网、页面关闭、按停机、断开实体开关、重新闭合、复位的输出。测量停止时间和惯性滑行，检查无自行重启。若网页无回执，先切动力，再核对热点、串口地址和协议。所有结果保留原始文件，未通过前不落地。
