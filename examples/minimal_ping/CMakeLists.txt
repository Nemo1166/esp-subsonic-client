cmake_minimum_required(VERSION 3.16)

# 指向本仓库 components/ 以便独立构建本示例
set(EXTRA_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/../../components)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(minimal_ping)