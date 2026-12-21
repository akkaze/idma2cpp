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
  -Wno-GENUNNAMED
  -Wno-UNOPTFLAT
)

enable_testing()

# add_vtb(<name> <top_module> <tb_cpp> SOURCES <sv...> [VERILATOR_ARGS <args...>])
function(add_vtb NAME TOP TB_SRC)
  cmake_parse_arguments(V "" "" "SOURCES;VERILATOR_ARGS" ${ARGN})

  add_executable(${NAME} ${TB_SRC})
  target_include_directories(${NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/cpp_model
    ${CMAKE_CURRENT_SOURCE_DIR}/verif/common
  )
  verilate(${NAME}
    SOURCES ${V_SOURCES}
    TOP_MODULE ${TOP}
    PREFIX V${TOP}
    VERILATOR_ARGS ${VL_ARGS} ${V_VERILATOR_ARGS}
  )
  add_test(NAME ${NAME} COMMAND ${NAME})
endfunction()

# 依赖目录：common_cells / axi / idma include
set(CC_DIR   ${CMAKE_CURRENT_SOURCE_DIR}/deps/common_cells)
set(CC_INC   ${CC_DIR}/include)
set(AXI_DIR  ${CMAKE_CURRENT_SOURCE_DIR}/deps/axi)
set(IDMA_INC ${IDMA_DIR}/src/include)
# 生成型 include（compute.svh 由 RDL 模板生成，优先于黄金 submodule 解析）
set(GEN_INC  ${CMAKE_CURRENT_SOURCE_DIR}/verif/include)
set(CC_ARGS  -I${GEN_INC} -I${CC_INC})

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

# ⑥ common_cells 存储家族（模型仓 common_cells2cpp，事务级，黄金 RTL 对拍）
add_vtb(tb_cc_fifo cc_fifo_wrap
        tb/tb_cc_fifo.cpp
        SOURCES ${CC_DIR}/src/cc_pkg.sv
                ${WRAP_DIR}/cc_fifo_wrap.sv ${CC_DIR}/src/cc_fifo.sv
        VERILATOR_ARGS ${CC_ARGS})

add_vtb(tb_cc_stream_fifo cc_stream_fifo_wrap
        tb/tb_cc_stream_fifo.cpp
        SOURCES ${CC_DIR}/src/cc_pkg.sv
                ${WRAP_DIR}/cc_stream_fifo_wrap.sv ${CC_DIR}/src/cc_stream_fifo.sv
                ${CC_DIR}/src/cc_fifo.sv
        VERILATOR_ARGS ${CC_ARGS})

add_vtb(tb_cc_passthrough_stream_fifo cc_passthrough_stream_fifo_wrap
        tb/tb_cc_passthrough_stream_fifo.cpp
        SOURCES ${WRAP_DIR}/cc_passthrough_stream_fifo_wrap.sv
                ${CC_DIR}/src/cc_passthrough_stream_fifo.sv
        VERILATOR_ARGS ${CC_ARGS})

add_vtb(tb_cc_spill_register_flushable cc_spill_register_flushable_wrap
        tb/tb_cc_spill_register_flushable.cpp
        SOURCES ${WRAP_DIR}/cc_spill_register_flushable_wrap.sv
                ${CC_DIR}/src/cc_spill_register_flushable.sv
        VERILATOR_ARGS ${CC_ARGS})

add_vtb(tb_cc_spill_register cc_spill_register_wrap
        tb/tb_cc_spill_register.cpp
        SOURCES ${WRAP_DIR}/cc_spill_register_wrap.sv ${CC_DIR}/src/cc_spill_register.sv
                ${CC_DIR}/src/cc_spill_register_flushable.sv
        VERILATOR_ARGS ${CC_ARGS})

add_vtb(tb_cc_stream_fifo_optimal cc_stream_fifo_optimal_d2_wrap
        tb/tb_cc_stream_fifo_optimal.cpp
        SOURCES ${CC_DIR}/src/cc_pkg.sv
                ${WRAP_DIR}/cc_stream_fifo_optimal_d2_wrap.sv
                ${CC_DIR}/src/cc_stream_fifo_optimal_wrap.sv
                ${CC_DIR}/src/cc_spill_register_flushable.sv
                ${CC_DIR}/src/cc_stream_fifo.sv ${CC_DIR}/src/cc_fifo.sv
        VERILATOR_ARGS ${CC_ARGS})

add_vtb(tb_cc_fall_through_register cc_fall_through_register_wrap
        tb/tb_cc_fall_through_register.cpp
        SOURCES ${CC_DIR}/src/cc_pkg.sv
                ${WRAP_DIR}/cc_fall_through_register_wrap.sv
                ${CC_DIR}/src/cc_fall_through_register.sv
                ${CC_DIR}/src/cc_fifo.sv
        VERILATOR_ARGS ${CC_ARGS})

# ⑦ backend：dataflow_element（字节缓冲，每 lane passthrough FIFO，LAT=1）
add_vtb(tb_dataflow_element dataflow_element_wrap
        tb/tb_dataflow_element.cpp
        SOURCES ${WRAP_DIR}/dataflow_element_wrap.sv
                ${IDMA_DIR}/src/backend/idma_dataflow_element.sv
                ${CC_DIR}/src/cc_passthrough_stream_fifo.sv
        VERILATOR_ARGS ${CC_ARGS})

# ⑧ backend：error_handler（错误响应功能，LAT=0；FSM 恢复归顶层）
add_vtb(tb_error_handler error_handler_wrap
        tb/tb_error_handler.cpp
        SOURCES ${CC_DIR}/src/cc_pkg.sv
                ${AXI_DIR}/src/axi_pkg.sv
                ${IDMA_DIR}/src/idma_pkg.sv
                ${CC_DIR}/src/cc_stream_fifo_optimal_wrap.sv
                ${CC_DIR}/src/cc_stream_fifo.sv
                ${CC_DIR}/src/cc_fifo.sv
                ${IDMA_DIR}/src/backend/idma_error_handler.sv
                ${WRAP_DIR}/error_handler_wrap.sv
        VERILATOR_ARGS ${CC_ARGS} -I${IDMA_INC})

# ⑨ midend：nd_midend（ND→1D 分解，流式发射，逐笔延迟注解 = 流式位置）
add_vtb(tb_nd_midend nd_midend_wrap
        tb/tb_nd_midend.cpp
        SOURCES ${CC_DIR}/src/cc_pkg.sv
                ${AXI_DIR}/src/axi_pkg.sv
                ${IDMA_DIR}/src/idma_pkg.sv
                ${CC_DIR}/src/cc_popcount.sv
                ${IDMA_DIR}/src/midend/idma_nd_midend.sv
                ${WRAP_DIR}/nd_midend_wrap.sv
        VERILATOR_ARGS ${CC_ARGS} -I${IDMA_INC})

# ⑩ frontend：desc64_reader（DMA 描述符译码，4 beat 取指数据流，LAT=0）
add_vtb(tb_desc64_reader desc64_reader_wrap
        tb/tb_desc64_reader.cpp
        SOURCES ${IDMA_DIR}/src/frontend/desc64/idma_desc64_reader.sv
                ${IDMA_DIR}/src/frontend/desc64/idma_desc64_reshaper.sv
                ${WRAP_DIR}/desc64_reader_wrap.sv
        VERILATOR_ARGS ${CC_ARGS} -I${IDMA_INC})

# ⑪ backend：channel_coupler（AW/W 通道耦合，credit 计数 + AW FIFO，LAT=1）
add_vtb(tb_channel_coupler channel_coupler_wrap
        tb/tb_channel_coupler.cpp
        SOURCES ${CC_DIR}/src/cc_pkg.sv
                ${AXI_DIR}/src/axi_pkg.sv
                ${CC_DIR}/src/cc_stream_fifo_optimal_wrap.sv
                ${CC_DIR}/src/cc_spill_register_flushable.sv
                ${CC_DIR}/src/cc_stream_fifo.sv ${CC_DIR}/src/cc_fifo.sv
                ${CC_DIR}/src/cc_fall_through_register.sv
                ${IDMA_DIR}/src/backend/idma_channel_coupler.sv
                ${WRAP_DIR}/channel_coupler_wrap.sv
        VERILATOR_ARGS ${CC_ARGS} -I${AXI_DIR}/include)

# ⑫ backend：otf_transpose（矩阵转置引擎，tile 乒乓，逐笔延迟=流式位置）
add_vtb(tb_otf_transpose otf_transpose_wrap
        tb/tb_otf_transpose.cpp
        SOURCES ${IDMA_DIR}/src/backend/idma_otf_transpose.sv
                ${WRAP_DIR}/otf_transpose_wrap.sv
        VERILATOR_ARGS ${CC_ARGS})

# ⑬ backend：otf_compute（计算调度器，转置路径，LAT=NE+1）
add_vtb(tb_otf_compute otf_compute_wrap
        tb/tb_otf_compute.cpp
        SOURCES ${CC_DIR}/src/cc_pkg.sv
                ${AXI_DIR}/src/axi_pkg.sv
                ${IDMA_DIR}/src/idma_pkg.sv
                ${IDMA_DIR}/src/backend/idma_otf_transpose.sv
                ${IDMA_DIR}/src/backend/idma_otf_compute.sv
                ${CC_DIR}/src/cc_passthrough_stream_fifo.sv
                ${WRAP_DIR}/otf_compute_wrap.sv
        VERILATOR_ARGS ${CC_ARGS} -I${IDMA_INC})

# ⑭ midend：rt_midend（实时事件驱动 ND 请求，cc_counter + RR 仲裁，LAT=2）
add_vtb(tb_rt_midend rt_midend_wrap
        tb/tb_rt_midend.cpp
        SOURCES ${CC_DIR}/src/cc_pkg.sv
                ${AXI_DIR}/src/axi_pkg.sv
                ${IDMA_DIR}/src/idma_pkg.sv
                ${CC_DIR}/src/cc_counter.sv
                ${CC_DIR}/src/cc_delta_counter.sv
                ${CC_DIR}/src/cc_lzc.sv
                ${CC_DIR}/src/cc_stream_arbiter.sv
                ${CC_DIR}/src/cc_rr_arb_tree.sv
                ${CC_DIR}/src/cc_stream_fifo.sv
                ${CC_DIR}/src/cc_fifo.sv
                ${CC_DIR}/src/cc_stream_demux.sv
                ${IDMA_DIR}/src/midend/idma_rt_midend.sv
                ${WRAP_DIR}/rt_midend_wrap.sv
        VERILATOR_ARGS ${CC_ARGS} -I${IDMA_INC})
