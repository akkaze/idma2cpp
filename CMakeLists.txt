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
set(OBI_DIR  ${CMAKE_CURRENT_SOURCE_DIR}/deps/obi)
set(AXIS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/deps/axi_stream)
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

# ⑩' frontend：inst64_events（性能事件组合逻辑，LAT=0）
add_vtb(tb_inst64_events inst64_events_wrap
        tb/tb_inst64_events.cpp
        SOURCES ${AXI_DIR}/src/axi_pkg.sv
                ${CC_DIR}/src/cc_popcount.sv
                ${IDMA_DIR}/src/frontend/inst64/idma_inst64_events.sv
                ${WRAP_DIR}/inst64_events_wrap.sv
        VERILATOR_ARGS ${CC_ARGS} -I${AXI_DIR}/include -I${IDMA_INC})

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

# ============================================================
# 生成型 RTL：backend / legalizer / transport_layer / backend_synth
# idma 上游用 Mako 模板（src/backend/tpl/*.tpl）配合协议数据库（src/db/*.yml）
# 渲染出这些模块，仓库里只存模板不存产物。此处把渲染命令接进 CMake，
# 产物落在 build/generated/，不写进 idma 子模块。
#
# 一次性环境准备：
#   uv venv .venv && uv pip install --python .venv/bin/python mako pyyaml
#
# 可用目标：
#   cmake --build build --target idma_gen_rtl   # 只生成 SV
#   cmake --build build --target idma_lint      # 生成 + Verilator 展平检查
# ============================================================
set(IDMA_GEN_PYTHON  ${CMAKE_CURRENT_SOURCE_DIR}/.venv/bin/python CACHE FILEPATH
    "渲染 .tpl 的 Python 解释器（需 mako、pyyaml）")
set(IDMA_GEN_OUT_DIR ${CMAKE_BINARY_DIR}/generated CACHE PATH
    "生成型 RTL 输出目录")
set(IDMA_BACKEND_IDS rw_axi CACHE STRING
    "要生成的 idma backend 配置 ID（分号分隔，取值见 idma/idma.mk 的 IDMA_BASE_IDS）")

set(IDMA_DB_DIR ${IDMA_DIR}/src/db)
set(IDMA_DB_FILES
  ${IDMA_DB_DIR}/idma_axi.yml
  ${IDMA_DB_DIR}/idma_axi_lite.yml
  ${IDMA_DB_DIR}/idma_axi_stream.yml
  ${IDMA_DB_DIR}/idma_init.yml
  ${IDMA_DB_DIR}/idma_obi.yml
  ${IDMA_DB_DIR}/idma_tilelink.yml)

# 渲染器自身：任一 mario 模块或模板变动都需要重新生成
set(IDMA_MARIO_SRC
  ${IDMA_DIR}/util/gen_idma.py
  ${IDMA_DIR}/util/mario/backend.py
  ${IDMA_DIR}/util/mario/database.py
  ${IDMA_DIR}/util/mario/dmopc.py
  ${IDMA_DIR}/util/mario/frontend.py
  ${IDMA_DIR}/util/mario/legalizer.py
  ${IDMA_DIR}/util/mario/synth.py
  ${IDMA_DIR}/util/mario/testbench.py
  ${IDMA_DIR}/util/mario/tracer.py
  ${IDMA_DIR}/util/mario/transport_layer.py
  ${IDMA_DIR}/util/mario/util.py
  ${IDMA_DIR}/util/mario/wave.py)

# 展平检查所需的叶子 RTL（各协议 manager + 后端叶子），按 ID 复用
set(IDMA_LINT_PKGS
  ${AXI_DIR}/src/axi_pkg.sv
  ${OBI_DIR}/src/obi_pkg.sv
  ${CC_DIR}/src/cc_pkg.sv
  ${IDMA_DIR}/src/idma_pkg.sv
  ${IDMA_DIR}/src/idma_float_pkg.sv)
set(IDMA_LINT_LEAF
  ${IDMA_DIR}/src/backend/idma_axi_read.sv
  ${IDMA_DIR}/src/backend/idma_axi_write.sv
  ${IDMA_DIR}/src/backend/idma_axil_read.sv
  ${IDMA_DIR}/src/backend/idma_axil_write.sv
  ${IDMA_DIR}/src/backend/idma_axis_read.sv
  ${IDMA_DIR}/src/backend/idma_axis_write.sv
  ${IDMA_DIR}/src/backend/idma_obi_read.sv
  ${IDMA_DIR}/src/backend/idma_obi_write.sv
  ${IDMA_DIR}/src/backend/idma_tilelink_read.sv
  ${IDMA_DIR}/src/backend/idma_tilelink_write.sv
  ${IDMA_DIR}/src/backend/idma_init_read.sv
  ${IDMA_DIR}/src/backend/idma_init_write.sv
  ${IDMA_DIR}/src/backend/idma_dataflow_element.sv
  ${IDMA_DIR}/src/backend/idma_otf_compute.sv
  ${IDMA_DIR}/src/backend/idma_otf_transpose.sv
  ${IDMA_DIR}/src/backend/idma_otf_mxquant.sv
  ${IDMA_DIR}/src/backend/idma_otf_mxdequant.sv
  ${IDMA_DIR}/src/backend/idma_channel_coupler.sv
  ${IDMA_DIR}/src/backend/idma_error_handler.sv
  ${IDMA_DIR}/src/backend/idma_legalizer_page_splitter.sv
  ${IDMA_DIR}/src/backend/idma_legalizer_pow2_splitter.sv)
set(IDMA_LINT_CC
  ${CC_DIR}/src/cc_fifo.sv
  ${CC_DIR}/src/cc_stream_fifo.sv
  ${CC_DIR}/src/cc_stream_fifo_optimal_wrap.sv
  ${CC_DIR}/src/cc_fall_through_register.sv
  ${CC_DIR}/src/cc_spill_register.sv
  ${CC_DIR}/src/cc_spill_register_flushable.sv
  ${CC_DIR}/src/cc_stream_fork.sv
  ${CC_DIR}/src/cc_stream_fork_dynamic.sv
  ${CC_DIR}/src/cc_stream_join.sv
  ${CC_DIR}/src/cc_stream_join_dynamic.sv
  ${CC_DIR}/src/cc_rr_arb_tree.sv
  ${CC_DIR}/src/cc_lzc.sv
  ${CC_DIR}/src/cc_counter.sv
  ${CC_DIR}/src/cc_delta_counter.sv
  ${CC_DIR}/src/cc_stream_arbiter.sv
  ${CC_DIR}/src/cc_stream_demux.sv
  ${CC_DIR}/src/cc_passthrough_stream_fifo.sv)

# 单条渲染规则：<entity> 模板 -> <out>；gen_idma.py 输出到 stdout，故走 sh 重定向
function(idma_gen_one ENTITY TPL OUT ID)
  set(_db "")
  foreach(_d IN LISTS IDMA_DB_FILES)
    string(APPEND _db " '${_d}'")
  endforeach()
  add_custom_command(
    OUTPUT  ${OUT}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${IDMA_GEN_OUT_DIR}
    COMMAND sh -c "'${IDMA_GEN_PYTHON}' '${IDMA_DIR}/util/gen_idma.py' --entity ${ENTITY} --tpl '${TPL}' --db${_db} --ids '${ID}' > '${OUT}'"
    DEPENDS ${IDMA_MARIO_SRC} ${TPL} ${IDMA_DB_FILES}
    COMMENT "生成 ${ENTITY} (${ID})"
    VERBATIM)
endfunction()

# 一个 ID 的四个产物 + 展平检查目标
function(idma_rtl_for_id ID)
  set(_gen
    ${IDMA_GEN_OUT_DIR}/idma_transport_layer_${ID}.sv
    ${IDMA_GEN_OUT_DIR}/idma_legalizer_${ID}.sv
    ${IDMA_GEN_OUT_DIR}/idma_backend_${ID}.sv
    ${IDMA_GEN_OUT_DIR}/idma_backend_synth_${ID}.sv)

  idma_gen_one(transport     ${IDMA_DIR}/src/backend/tpl/idma_transport_layer.sv.tpl
                            ${IDMA_GEN_OUT_DIR}/idma_transport_layer_${ID}.sv ${ID})
  idma_gen_one(legalizer     ${IDMA_DIR}/src/backend/tpl/idma_legalizer.sv.tpl
                            ${IDMA_GEN_OUT_DIR}/idma_legalizer_${ID}.sv       ${ID})
  idma_gen_one(backend       ${IDMA_DIR}/src/backend/tpl/idma_backend.sv.tpl
                            ${IDMA_GEN_OUT_DIR}/idma_backend_${ID}.sv         ${ID})
  idma_gen_one(synth_wrapper ${IDMA_DIR}/src/backend/tpl/idma_backend_synth.sv.tpl
                            ${IDMA_GEN_OUT_DIR}/idma_backend_synth_${ID}.sv   ${ID})

  add_custom_target(idma_gen_rtl_${ID} DEPENDS ${_gen})

  # 生成型模块的类型参数默认是 logic，必须以 synth wrapper 为 top 才能绑定具体类型
  add_custom_target(idma_lint_${ID}
    COMMAND ${VERILATOR_EXECUTABLE} --lint-only --assert -Wall -Wno-fatal
            -Wno-DECLFILENAME -Wno-UNUSEDSIGNAL -Wno-UNUSEDPARAM -Wno-WIDTHTRUNC
            -Wno-WIDTHEXPAND -Wno-SYNCASYNCNET -Wno-PINCONNECTEMPTY -Wno-GENUNNAMED
            -Wno-UNOPTFLAT -Wno-TIMESCALEMOD -Wno-MULTIDRIVEN
            -I${CC_INC} -I${AXI_DIR}/include -I${OBI_DIR}/include
            -I${AXIS_DIR}/include -I${IDMA_INC} -I${GEN_INC}
            ${IDMA_LINT_PKGS} ${IDMA_LINT_LEAF} ${IDMA_LINT_CC} ${_gen}
            --top-module idma_backend_synth_${ID}
    DEPENDS idma_gen_rtl_${ID}
    COMMENT "Verilator 展平检查 idma_backend_synth_${ID}"
    VERBATIM)

  # ctest 通过重新调用 build 目标，保证生成先于检查
  add_test(NAME idma_rtl_${ID}
           COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target idma_lint_${ID})
endfunction()

execute_process(
  COMMAND ${IDMA_GEN_PYTHON} -c "import mako, yaml"
  RESULT_VARIABLE IDMA_GEN_PY_OK
  OUTPUT_QUIET ERROR_QUIET)
if(IDMA_GEN_PY_OK EQUAL 0)
  set(_gen_targets "")
  set(_lint_targets "")
  foreach(_id IN LISTS IDMA_BACKEND_IDS)
    idma_rtl_for_id(${_id})
    list(APPEND _gen_targets  idma_gen_rtl_${_id})
    list(APPEND _lint_targets idma_lint_${_id})
  endforeach()
  add_custom_target(idma_gen_rtl DEPENDS ${_gen_targets})
  add_custom_target(idma_lint    DEPENDS ${_lint_targets})
  message(STATUS "生成型 RTL:      ${IDMA_BACKEND_IDS} -> ${IDMA_GEN_OUT_DIR}")
else()
  message(WARNING
    "跳过生成型 RTL（${IDMA_GEN_PYTHON} 缺少 mako/pyyaml）。"
    "如需启用：uv venv .venv && uv pip install --python .venv/bin/python mako pyyaml")
endif()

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

# ⑮ 生成型 backend 端到端对拍（rw_axi：1D 拷贝，AXI 从端模型 + 拷贝语义 Scoreboard）
#    依赖 idma_gen_rtl_rw_axi 先生成 RTL；若配置里没启用 rw_axi 则跳过。
if(TARGET idma_gen_rtl_rw_axi)
  add_vtb(tb_backend_axi backend_axi_wrap
          tb/tb_backend_axi.cpp
          SOURCES ${IDMA_LINT_PKGS} ${IDMA_LINT_LEAF} ${IDMA_LINT_CC}
                  ${IDMA_GEN_OUT_DIR}/idma_legalizer_rw_axi.sv
                  ${IDMA_GEN_OUT_DIR}/idma_transport_layer_rw_axi.sv
                  ${IDMA_GEN_OUT_DIR}/idma_backend_rw_axi.sv
                  ${IDMA_GEN_OUT_DIR}/idma_backend_synth_rw_axi.sv
                  ${WRAP_DIR}/backend_axi_wrap.sv
          VERILATOR_ARGS ${CC_ARGS} -I${AXI_DIR}/include -I${OBI_DIR}/include
                         -I${AXIS_DIR}/include -I${IDMA_INC} -Wno-UNDRIVEN)
  add_dependencies(tb_backend_axi idma_gen_rtl_rw_axi)

  # ⑯ 端到端：inst64 Xdma 前端 -> ND midend -> backend rw_axi -> AXI 从端
  add_vtb(tb_e2e_inst64 inst64_top_wrap
          tb/tb_e2e_inst64.cpp
          SOURCES ${IDMA_LINT_PKGS} ${IDMA_LINT_LEAF} ${IDMA_LINT_CC}
                  ${IDMA_GEN_OUT_DIR}/idma_legalizer_rw_axi.sv
                  ${IDMA_GEN_OUT_DIR}/idma_transport_layer_rw_axi.sv
                  ${IDMA_GEN_OUT_DIR}/idma_backend_rw_axi.sv
                  ${IDMA_GEN_OUT_DIR}/idma_backend_synth_rw_axi.sv
                  ${IDMA_DIR}/src/frontend/inst64/idma_inst64_top.sv
                  ${IDMA_DIR}/src/frontend/inst64/idma_inst64_events.sv
                  ${IDMA_DIR}/src/frontend/inst64/idma_inst64_snitch_pkg.sv
                  ${IDMA_DIR}/src/frontend/inst64/idma_inst64_compute_pkg.sv
                  ${IDMA_DIR}/src/midend/idma_nd_midend.sv
                  ${IDMA_DIR}/src/frontend/idma_transfer_id_gen.sv
                  ${AXI_DIR}/src/axi_rw_join.sv
                  ${CC_DIR}/src/cc_addr_decode.sv
                  ${CC_DIR}/src/cc_stream_mux.sv
                  ${CC_DIR}/src/cc_popcount.sv
                  ${WRAP_DIR}/inst64_top_wrap.sv
          VERILATOR_ARGS ${CC_ARGS} -I${AXI_DIR}/include -I${OBI_DIR}/include
                         -I${AXIS_DIR}/include -I${IDMA_INC} -Wno-UNDRIVEN)
  add_dependencies(tb_e2e_inst64 idma_gen_rtl_rw_axi)
endif()
