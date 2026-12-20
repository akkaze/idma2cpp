cmake_minimum_required(VERSION 3.16)
project(idma2cpp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Verilator 官方 CMake 包（提供 verilate() 函数）
find_program(VERILATOR_EXECUTABLE verilator REQUIRED)
execute_process(
  COMMAND ${VERILATOR_EXECUTABLE} -getenv VERILATOR_ROOT
  OUTPUT_VARIABLE VERILATOR_ROOT
  OUTPUT_STRIP_TRAILING_WHITESPACE
)
find_package(verilator HINTS ${VERILATOR_ROOT} REQUIRED)
message(STATUS "Verilator:      ${VERILATOR_EXECUTABLE}")
message(STATUS "VERILATOR_ROOT: ${VERILATOR_ROOT}")

# 黄金 RTL 来自 idma 子模块，不在本仓库修改
set(IDMA_DIR ${CMAKE_CURRENT_SOURCE_DIR}/idma)
set(WRAP_DIR ${CMAKE_CURRENT_SOURCE_DIR}/verif/wrappers)

set(VL_ARGS
  --assert
  -Wall
  -Wno-DECLFILENAME
  -Wno-UNUSEDSIGNAL
  -Wno-UNUSEDPARAM
  -Wno-WIDTHTRUNC
  -Wno-WIDTHEXPAND
  -Wno-SYNCASYNCNET
  -Wno-PINCONNECTEMPTY
)

enable_testing()

# add_vtb(<name> <top_module> <tb_cpp> SOURCES <sv...>)
function(add_vtb NAME TOP TB_SRC)
  cmake_parse_arguments(V "" "" "SOURCES" ${ARGN})

  add_executable(${NAME} ${TB_SRC})
  target_include_directories(${NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/cpp_model
    ${CMAKE_CURRENT_SOURCE_DIR}/verif/common
  )
  verilate(${NAME}
    SOURCES ${V_SOURCES}
    TOP_MODULE ${TOP}
    PREFIX V${TOP}
    VERILATOR_ARGS ${VL_ARGS}
  )
  add_test(NAME ${NAME} COMMAND ${NAME})
endfunction()

# ① 纯组合：解码/对齐，LAT=0
add_vtb(tb_legalizer_pow2_splitter legalizer_pow2_splitter_wrap
        tb/tb_legalizer_pow2_splitter.cpp
        SOURCES
          ${WRAP_DIR}/legalizer_pow2_splitter_wrap.sv
          ${IDMA_DIR}/src/backend/idma_legalizer_pow2_splitter.sv)

# ② 时序计数器：issue/retire 驱动，输出寄存一拍，LAT=1
add_vtb(tb_transfer_id_gen transfer_id_gen_wrap
        tb/tb_transfer_id_gen.cpp
        SOURCES
          ${WRAP_DIR}/transfer_id_gen_wrap.sv
          ${IDMA_DIR}/src/frontend/idma_transfer_id_gen.sv)

# ③ 纯组合：页边界拆分，LAT=0
add_vtb(tb_legalizer_page_splitter legalizer_page_splitter_wrap
        tb/tb_legalizer_page_splitter.cpp
        SOURCES
          ${WRAP_DIR}/legalizer_page_splitter_wrap.sv
          ${IDMA_DIR}/src/backend/idma_legalizer_page_splitter.sv)

# ④ 纯组合：INIT 读响应到 buffer，LAT=0
add_vtb(tb_init_read init_read_wrap
        tb/tb_init_read.cpp
        SOURCES
          ${WRAP_DIR}/init_read_wrap.sv
          ${IDMA_DIR}/src/backend/idma_init_read.sv)

# ⑤ 纯组合：buffer 到 INIT 写请求，LAT=0
add_vtb(tb_init_write init_write_wrap
        tb/tb_init_write.cpp
        SOURCES
          ${WRAP_DIR}/init_write_wrap.sv
          ${IDMA_DIR}/src/backend/idma_init_write.sv)
