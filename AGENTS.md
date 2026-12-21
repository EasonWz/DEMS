## 项目目录

├── README.md
├── .gitignore
│
├── linux/                  # RK3506 应用程序
│   ├── include/
│   ├── src/
│   ├── Makefile
│   └── build/
│
├── stm32/                  # STM32 固件工程
│   └── README.md
│
├── common/                 # 双端共用代码
│   └── README.md
│
├── docs/                   # 项目文档
│   ├── requirements.md
│   └── hardware.md
│
├── tests/                  # 测试程序
│   └── README.md
│
└── tools/                  # 辅助开发工具
    └── README.md


## git提交规范


| 前缀 | 用途 |
|---|---|
| `feat` | 新增功能 |
| `fix` | 修复 Bug |
| `docs` | 文档修改 |
| `refactor` | 代码重构 |
| `test` | 测试相关 |
| `build` | 构建系统修改 |
| `chore` | 工程维护 |
| `perf` | 性能优化 |