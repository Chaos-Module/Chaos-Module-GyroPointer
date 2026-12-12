# 触控点

CH-POINTER-001，Figma 44:954。按百分比缩放校准后的相对位移，切页重置，边缘滑动，静止确认。传感器、指针绘制与系统输入由宿主提供。

Apache-2.0。使用主仓 sdk/include/cube_plugin.h。主机检查命令为 `clang -Wall -Wextra -Werror -I../../sdk/include tests.c -o /tmp/gyro_pointer && /tmp/gyro_pointer`。

仅打包 P67 3.101.043。实体触摸或无效样本会中止等待，恢复后重新计时。主机测试覆盖切页、计时回绕、实体接管和边缘手势。佩戴方向、漂移及连续点击仍需实机验证。
