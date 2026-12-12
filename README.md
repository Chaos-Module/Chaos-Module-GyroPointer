# 触控点

CH-POINTER-001，Figma 44:954。按百分比缩放校准后的相对位移，切页重置，边缘滑动，静止确认。传感器、指针绘制与系统输入由宿主提供。

Apache-2.0。使用主仓 sdk/include/cube_plugin.h。主机检查命令为 `clang -Wall -Wextra -Werror -I../../sdk/include tests.c -o /tmp/gyro_pointer && /tmp/gyro_pointer`。

开发中，仅主机模型测试。缺少已核验的目标适配器，构建器禁止打包。
