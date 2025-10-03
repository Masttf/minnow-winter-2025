# Minnow 网络项目结构说明

## 项目概述

Minnow 是斯坦福大学 CS144 计算机网络课程的实验项目，它实现了一个完整的 TCP/IP 协议栈。这个项目从最基础的字节流抽象开始，逐步构建起网络接口、路由器和完整的 TCP 协议实现。

## 核心概念

### 1. 可靠字节流 (Reliable Byte Stream)
- **位置**: `src/byte_stream.cc`, `src/byte_stream.hh`
- **功能**: 在内存中实现一个有限容量的字节流，支持写入端和读取端
- **特点**:
  - 流控制（根据容量限制写入）
  - 有序字节传输
  - 结束标记（EOF）

### 2. 流重组器 (Stream Reassembler)
- **位置**: `src/reassembler.cc`, `src/reassembler.hh`
- **功能**: 将乱序到达的字节片段重新组装成有序的字节流
- **应用**: TCP 协议中处理乱序数据包

### 3. TCP 接收器 (TCP Receiver)
- **位置**: `src/tcp_receiver.cc`, `src/tcp_receiver.hh`
- **功能**:
  - 处理传入的 TCP 段
  - 管理序列号和确认号
  - 实现流量控制窗口

### 4. TCP 发送器 (TCP Sender)
- **位置**: `src/tcp_sender.cc`, `src/tcp_sender.hh`
- **功能**:
  - 发送 TCP 段
  - 处理重传和超时
  - 实现拥塞控制

### 5. 网络接口 (Network Interface)
- **位置**: `src/network_interface.cc`, `src/network_interface.hh`
- **功能**:
  - ARP 协议实现
  - 以太网帧封装/解封装
  - IP 地址到 MAC 地址的映射

### 6. 路由器 (Router)
- **位置**: `src/router.cc`, `src/router.hh`
- **功能**:
  - IP 数据包转发
  - 路由表查找
  - 多接口管理

## 应用程序

### 1. endtoend.cc - 端到端通信演示
**这是最复杂和最完整的演示程序**，展示了整个网络栈的协作：

```
[客户端主机] <--以太网--> [客户端路由器] <--UDP隧道--> [服务器路由器] <--以太网--> [服务器主机]
```

**网络拓扑**:
- 客户端网段: 192.168.0.0/16
- 服务器网段: 172.16.0.0/12
- 公网段: 10.0.0.0/8

**工作流程**:
1. 创建模拟的网络环境（主机、路由器、网络接口）
2. 建立路由表，配置数据包转发规则
3. 使用事件循环处理网络事件
4. 实现双向数据传输

### 2. webget.cc - HTTP 客户端
- **功能**: 使用 TCP 套接字获取 HTTP 网页
- **演示**: 应用层如何使用 TCP 协议

### 3. 其他网络工具
- `tcp_ipv4.cc`: TCP over IPv4 的基本演示
- `tcp_native.cc`: 使用操作系统原生 TCP 栈

## 辅助工具 (util/)

### 核心网络类
- `socket.hh/cc`: 套接字封装
- `file_descriptor.hh/cc`: 文件描述符 RAII 封装
- `address.hh/cc`: IP 地址和端口管理
- `eventloop.hh/cc`: 事件循环，处理 I/O 多路复用

### 协议实现
- `tcp_segment.hh/cc`: TCP 段的序列化/反序列化
- `ipv4_header.hh/cc`: IPv4 头部处理
- `ethernet_header.hh/cc`: 以太网头部处理
- `arp_message.hh/cc`: ARP 消息处理

### TCP 套接字实现
- `tcp_minnow_socket.hh`: TCP 套接字接口
- `tcp_over_ip.hh/cc`: TCP over IP 封装

## 测试框架 (tests/)

测试文件按功能模块组织：
- `byte_stream_*.cc`: 字节流测试
- `reassembler_*.cc`: 重组器测试
- `recv_*.cc`: TCP 接收器测试
- `send_*.cc`: TCP 发送器测试

## 编译和运行

```bash
# 配置构建
cmake -S . -B build

# 编译
cmake --build build

# 运行测试
cmake --build build --target test

# 运行端到端演示（需要两个终端）
# 终端1（服务器）：
./build/apps/endtoend server bounce_host bounce_port

# 终端2（客户端）：
./build/apps/endtoend client bounce_host bounce_port
```

## 学习路径

1. **第0关**: 实现字节流 (`byte_stream`)
2. **第1关**: 实现流重组器 (`reassembler`)
3. **第2关**: 实现 TCP 接收器 (`tcp_receiver`)
4. **第3关**: 实现 TCP 发送器 (`tcp_sender`)
5. **第4关**: 实现网络接口 (`network_interface`)
6. **第5关**: 实现路由器 (`router`)
7. **第6-7关**: 综合应用和性能优化

## 技术要点

### 现代 C++ 特性
- RAII (Resource Acquisition Is Initialization)
- 智能指针的适度使用
- 移动语义
- const 正确性
- 异常安全

### 网络编程概念
- 事件驱动编程
- I/O 多路复用 (poll/epoll)
- 异步编程模式
- 协议栈分层设计

### 性能考虑
- 零拷贝技术
- 内存池管理
- 批量处理
- 缓存友好的数据结构

这个项目帮助学生深入理解网络协议的实现细节，从应用层一直到链路层，是学习网络编程和协议设计的优秀实践项目。
