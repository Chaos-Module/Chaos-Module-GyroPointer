# 触控点

CH-POINTER-001，Figma 44:954。按百分比缩放校准后的相对位移，切页重置，边缘滑动，静止确认。传感器、指针绘制与系统输入由宿主提供。

Apache-2.0。经项目权利人授权，直接移入 WenHuaYiYang/Chaos-Module 的 b2dcd6b9 版本 supervisor/src/gyro_pointer/{logic,config}.rs。保留旧版传感器校准、运动滤波、边缘和停留手势逻辑。首次读取旧 GTP1 至 GTP4，Cube 私有设置优先。主仓运行 `python tests/run_native_checks.py`。

面向 P67 3.101.043 和 4.103.053，按固件独立打包。实体触摸或无效样本会中止等待，恢复后重新计时。主机测试覆盖切页、计时回绕、实体接管和边缘手势。佩戴方向、漂移及连续点击仍需实机验证。
