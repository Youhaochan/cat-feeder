# Cat Feeder V10 · 旋扣直驱自动喂食器

一台可 3D 打印的双层拨轮喂食器。粮桶旋扣固定，滑道和猫碗可拆卸。ESP32-S3-CAM、DRV8871 和降压模块直接接线，底板预留 60 × 80 mm 洞洞板安装位，无需定制 PCB。

![V10 整机预览](model/output/v10/assembly.png)

## 打印和装配

1. 先看[装配说明](model/docs/v10.md)和[五金清单](model/output/v10/hardware.csv)。电机需带 AB 相编码器，按钮、保险丝和总开关等电气件见[模块接线说明](firmware/hardware/module_wiring/README.md)。
2. 下载并解压[打印包](model/output/v10/print_pack.zip)，在本地浏览器打开 `assembly_guide.html` 查看分步装配，打开 `viewer.html` 比较拨轮。GitHub 页面可直接查看[整机爆炸图](model/output/v10/assembly_exploded.png)和[剖视图](model/output/v10/section.png)。
3. 按[打印清单](model/output/v10/print_parts.csv)从 [STL 目录](model/output/v10/stl)选 16 个通用件、1 个机架和 1 对拨轮，合计 **19 件**。另有两个卡扣试片，建议先试打。
4. 修改结构可下载[整机 STEP](model/output/v10/step/assembly.step)、[爆炸 STEP](model/output/v10/step/assembly_exploded.step) 或 [24 个单件 STEP](model/output/v10/step/parts)。

## 模块直连和固件

[接线图](firmware/hardware/module_wiring/模块接线图.png)展示电源、电机和按钮。**编码器的四根线请看[逐根接线表](firmware/hardware/module_wiring/逐根接线表.csv)**。图中的 GPIO 编号以开发板丝印为准。

用 PlatformIO 打开 [firmware](firmware) 目录。USB 转串口用 `esp32s3_uart`，原生 USB 用 `esp32s3_usb`。例如在仓库根目录执行以下命令。

```bash
cd firmware
pio run -e esp32s3_uart
pio run -e esp32s3_uart -t upload
pio device monitor -b 115200
```

未配置联网时可用按钮和串口。需要网页、定时和相机时，把 [network_config.example.h](firmware/include/network_config.example.h) 复制为同目录下的 `network_config.h`，在本地填写网络和密码后重新烧录。请勿公开配置文件或含凭据的固件。详见[固件说明](firmware/README.md)和[手机控制与标定](firmware/docs/手机控制与相机.md)。

首次空仓试转 1 圈，从桶口俯视确认正常送料方向为逆时针。固件默认按每输出轴圈 22,000 个计数计算，采用 11 周期、四倍频、500:1 减速比。更换电机后需核对 [kCountsPerTurn](firmware/include/feed_session.h)。堵转换向后固件会沿用新方向，需复查出粮。机器按圈数控制，无称重反馈，请按实际粮种称重标定。

## 从源码重新导出

使用 Python 3.12，在仓库根目录执行以下命令。导出器会更新 `model/output/v10/` 下的模型、预览和[几何检查报告](model/output/v10/geometry_report.json)。

```bash
cd model
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r requirements.txt
python -m export.export_v10
```

主模型在 [cad/v10.py](model/cad/v10.py)。几何与网格检查不能验证打印公差、满仓启动、卡粮或长期可靠性，使用前请在实机上测试。
