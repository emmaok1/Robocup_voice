cmake_minimum_required(VERSION 3.0.2)
project(voice)

add_compile_options(-std=c++11)

find_package(catkin REQUIRED COMPONENTS roscpp std_msgs)

catkin_package()

include_directories(
  include
  ${catkin_INCLUDE_DIRS}
  # 如果 SDK 头文件不在标准路径，添加实际路径，例如：
  # /path/to/aikit/include
)

# 自动检测架构，设置链接库目录
EXECUTE_PROCESS( COMMAND uname -m COMMAND tr -d '\n' OUTPUT_VARIABLE ARCHITECTURE )
message( STATUS "Architecture: ${ARCHITECTURE}" )
if (${ARCHITECTURE} MATCHES "64")
  link_directories(
    ${catkin_LIBRARIES_DIRS}
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/x64
  )
else()
  link_directories(
    ${catkin_LIBRARIES_DIRS}
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/x86
  )
endif()

# 只编译 TTS 节点
add_executable(xf_tts_node
  src/xf_tts_node.cpp
)

target_link_libraries(xf_tts_node
  ${catkin_LIBRARIES}
  aikit          # 你的 AIKIT 库
  rt
  dl
  pthread
  asound         # ALSA 音频库
)
