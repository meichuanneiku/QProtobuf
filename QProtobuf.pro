QT -= gui

CONFIG += c++11 console
CONFIG -= app_bundle

DEFINES += QT_DEPRECATED_WARNINGS

#-----------------------------------------------------------
# Protobuf 集成配置（Qt 5.12 / C++11 / qmake）
#-----------------------------------------------------------

# .proto 定义目录与生成代码输出目录
PROTO_DIR = $$PWD/proto
GEN_DIR   = $$PWD/generated

#-----------------------------------------------------------
# Protobuf 依赖来源（二选一），third_party 按目标平台分目录存放：
#   third_party/protobuf/include/          头文件，全平台共用一份
#   third_party/protobuf/<平台目录>/bin/    该平台 protoc（构建机原生运行）
#   third_party/protobuf/<平台目录>/lib/    该平台 libprotobuf.a 静态库
#                                          （供目标机链接）+ protoc 所需 so
# 平台目录命名 <系统>-<架构>[-编译器]，Windows 因 MinGW/MSVC 产物 ABI
# 互不兼容而按编译器再分：
#   linux-x86_64 / linux-aarch64 / windows-mingw-x64 / windows-msvc-x64
# 新增平台产物获取（以 Kylin ARM 为例）：
#   在同版本源上 apt install protobuf-compiler libprotobuf-dev（版本须同为 3.6.1），
#   拷贝 /usr/bin/protoc、libprotobuf.a、libprotoc.so.17、libprotobuf.so.17
#   至对应平台目录，再执行两条 patchelf（libprotoc 写 '$ORIGIN'，protoc 写 '$ORIGIN/../lib'）
# 可选：USE_SYSTEM_PROTOBUF=1 改用系统安装的 protobuf（apt/yum 等），
#       此时 protoc 取 PATH 中的版本，须与 libprotobuf 版本一致
#-----------------------------------------------------------
USE_SYSTEM_PROTOBUF =
PROTOBUF_HOME = $$PWD/third_party/protobuf

# 按构建平台自动选择平台目录（交叉编译时目标架构与构建机不同，请手工覆盖 PROTO_PLATFORM）
linux {
    contains(QMAKE_HOST.arch, x86_64|amd64): PROTO_PLATFORM = linux-x86_64
    contains(QMAKE_HOST.arch, aarch64|arm64): PROTO_PLATFORM = linux-aarch64
}
win32 {
    win32-g++: PROTO_PLATFORM = windows-mingw-x64
    else: win32-msvc: PROTO_PLATFORM = windows-msvc-x64
}

isEmpty(USE_SYSTEM_PROTOBUF) {
    PROTO_PLATFORM_DIR = $$PROTOBUF_HOME/$$PROTO_PLATFORM
    !exists($$PROTO_PLATFORM_DIR/bin/protoc) {
        error("缺少 $$PROTO_PLATFORM 平台的 protobuf 产物，请按本文件顶部说明准备 third_party/protobuf/$$PROTO_PLATFORM/（或设 USE_SYSTEM_PROTOBUF=1 改用系统安装）")
    }
    PROTOC = $$PROTO_PLATFORM_DIR/bin/protoc              # 平台目录内 protoc
    INCLUDEPATH += $$PROTOBUF_HOME/include $$GEN_DIR      # 共用头文件
    LIBS += -L$$PROTO_PLATFORM_DIR/lib -lprotobuf         # 平台目录内静态库
    unix: LIBS += -lz -lm -lpthread                       # libprotobuf.a 的系统库依赖
    win32: LIBS += -lws2_32                               # MinGW/MSVC 下 protobuf 的 Winsock 依赖
} else {
    PROTOC = protoc
    INCLUDEPATH += $$GEN_DIR
    LIBS += -lprotobuf
}

# 参与自动生成的 .proto 文件列表（新增 .proto 后重新 qmake 即可纳入）
PROTO_FILES += $$files($$PROTO_DIR/*.proto)

# 输出目录不存在时先创建（Windows 与 Unix 的 mkdir 语法不同）
win32 {
    PROTO_MKDIR = if not exist $$shell_quote($$GEN_DIR) mkdir $$shell_quote($$GEN_DIR)
} else {
    PROTO_MKDIR = mkdir -p $$shell_quote($$GEN_DIR)
}

# QMAKE_EXTRA_COMPILERS：make 阶段对每个 .proto 自动执行 protoc，
# 生成 .pb.h/.pb.cc，其中 .pb.cc 汇入 GENERATED_SOURCES 参与编译链接
protobuf_generator.name = protoc ${QMAKE_FILE_IN}
protobuf_generator.input = PROTO_FILES
protobuf_generator.output = $$GEN_DIR/${QMAKE_FILE_BASE}.pb.cc
# 注意：输入文件用 $$PROTO_DIR/${QMAKE_FILE_BASE}.proto 拼绝对路径——
# protoc 要求文件路径必须是 --proto_path 的精确前缀，而 ${QMAKE_FILE_IN}
# 会被 qmake 相对化，与绝对路径的 --proto_path 不匹配导致报错
protobuf_generator.commands = $$PROTO_MKDIR && $$PROTOC --proto_path=$$shell_quote($$PROTO_DIR) --cpp_out=$$shell_quote($$GEN_DIR) $$PROTO_DIR/${QMAKE_FILE_BASE}.proto
protobuf_generator.variable_out = GENERATED_SOURCES
protobuf_generator.dependency_type = TYPE_C
QMAKE_EXTRA_COMPILERS += protobuf_generator

# make clean 时同时删除 protoc 生成文件
QMAKE_CLEAN += $$GEN_DIR/*.pb.cc $$GEN_DIR/*.pb.h

SOURCES += \
        main.cpp \
        protobufutil.cpp

HEADERS += \
        protobufutil.h

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
