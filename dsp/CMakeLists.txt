# Linux build of the FxSound DSP engine (DfxDsp).
# The Windows build keeps using DfxDsp.vcxproj; this file is ignored there.
#
# Targets:
#   fxptutil         utility modules shared with audiopassthru (strings, files, math, registry
#                    shim); no audio-system code, no PipeWire
#   dfxdsp           the DSP engine (static library)
#   dfxdsp_harness   golden-reference harness (web/dsp-tutorial/tests/golden/harness.cpp)
cmake_minimum_required(VERSION 3.16)
project(dfxdsp LANGUAGES C CXX)

if(WIN32)
  message(FATAL_ERROR "On Windows build DfxDsp with DfxDsp.vcxproj")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(FX_REPO_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(FX_APT_SRC ${FX_REPO_ROOT}/audiopassthru/src)

# Same defines and include order as DfxDsp.vcxproj, with the Linux compatibility headers first.
set(FX_DSP_DEFINES _LIB PT_NON_MFC DSPSOFT_TARGET PT_DSP_BUILD=PT_DSP_DFX)
set(FX_DSP_INCLUDES
  ${CMAKE_CURRENT_SOURCE_DIR}/platform/linux
  ${CMAKE_CURRENT_SOURCE_DIR}/ptutil/include
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${FX_REPO_ROOT}/audiopassthru/include)

# The legacy code base predates modern warnings; enable them explicitly when cleaning up.
option(FX_DSP_WARNINGS "Compile DfxDsp with -Wall" OFF)

# ---- fxptutil ------------------------------------------------------------------------------
# pstrWide.cpp is stored as UTF-16, which GCC cannot read: build a UTF-8 copy.
set(FX_PSTRWIDE_UTF8 ${CMAKE_CURRENT_BINARY_DIR}/generated/pstrWide.cpp)
find_program(ICONV_EXECUTABLE iconv REQUIRED)
add_custom_command(
  OUTPUT ${FX_PSTRWIDE_UTF8}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/generated
  # Redirect instead of -o: libiconv (e.g. from conda) has no -o option.
  COMMAND sh -c "\"$1\" -f UTF-16 -t UTF-8 \"$2\" > \"$3\"" sh ${ICONV_EXECUTABLE} ${FX_APT_SRC}/pstr/pstrWide.cpp ${FX_PSTRWIDE_UTF8}
  DEPENDS ${FX_APT_SRC}/pstr/pstrWide.cpp
  COMMENT "Converting pstrWide.cpp from UTF-16 to UTF-8"
  VERBATIM)

add_library(fxptutil STATIC
  ${FX_APT_SRC}/FILE/FileGeneral.cpp
  ${FX_APT_SRC}/FILE/FileDateLinux.cpp
  ${FX_APT_SRC}/MTH/MthBuffer.cpp
  ${FX_APT_SRC}/MTH/MthUtil.cpp
  ${FX_APT_SRC}/MTH/Mthfreq.cpp
  ${FX_APT_SRC}/MRY/Mry.cpp
  ${FX_APT_SRC}/pstr/pstr.cpp
  ${FX_APT_SRC}/pstr/pstrArray.cpp
  ${FX_APT_SRC}/pstr/pstrArraySort.cpp
  ${FX_APT_SRC}/pstr/pstrExtension.cpp
  ${FX_PSTRWIDE_UTF8}
  ${FX_APT_SRC}/SLOUT/Slout.cpp
  ${FX_APT_SRC}/reg/regLinux.cpp)
target_compile_definitions(fxptutil PRIVATE ${FX_DSP_DEFINES})
target_include_directories(fxptutil PRIVATE ${FX_DSP_INCLUDES} ${FX_APT_SRC}/pstr)
if(NOT FX_DSP_WARNINGS)
  target_compile_options(fxptutil PRIVATE -w)
endif()

# ---- dfxdsp --------------------------------------------------------------------------------
# Sources from DfxDsp.vcxproj, minus Windows-only wave I/O (Pwav.cpp, PwavIO.cpp, PwavUtil.cpp:
# waveIn/waveOut/mmio). Only PwavConvert.cpp is used by the engine. DLY8.ASM is not built on
# Windows either.
add_library(dfxdsp STATIC
  DfxDsp.cpp
  DfxDspEq.cpp
  DfxDspPreset.cpp
  DfxDspPrivate.cpp
  DfxDspRegistry.cpp
  ptComSftDfx/Comsftwr.c
  ptComSftDfx/ComsftwrCPP.cpp
  ptechDsp/Aural/Aural032/Auralp32.c
  ptechDsp/Aural/Aural0/Auralp.c
  ptechDsp/Dly32/Dly832/dly8p32.c
  ptechDsp/Dly8/Dly8p.c
  ptechDsp/Lex/Lex16/Lex16.c
  ptechDsp/Lex/Lex32/Lex32.c
  ptechDsp/Maximizer/Maxi16/Maxi16.c
  ptechDsp/Maximizer/Maxi32/Maxi32.c
  ptechDsp/Peq/Peq832/peq8p32.c
  ptechDsp/Peq/Peq8/peq8p.c
  ptechDsp/Play/Play16/Play16.c
  ptechDsp/Play/Play32/Play32.c
  ptechDsp/wide/Wide16/Wide16.c
  ptechDsp/wide/Wide32/Wide32.c
  ptutil/COM/Com.cpp
  ptutil/COM/Comeprom.cpp
  ptutil/COM/Comget.cpp
  ptutil/COM/ComMem.cpp
  ptutil/COM/Compass.cpp
  ptutil/COM/Comread.cpp
  ptutil/COM/Comwave.cpp
  ptutil/COM/Comwrite.cpp
  ptutil/dfxp/dfxpComm.cpp
  ptutil/dfxp/dfxpEq.cpp
  ptutil/dfxp/dfxpGet.cpp
  ptutil/dfxp/dfxpInit.cpp
  ptutil/dfxp/dfxpProcessClear.cpp
  ptutil/dfxp/dfxpProcess.cpp
  ptutil/dfxp/dfxpProcessInt.cpp
  ptutil/dfxp/dfxpProcessReal.cpp
  ptutil/dfxp/dfxpQnt.cpp
  ptutil/dfxp/dfxpQuit.cpp
  ptutil/dfxp/dfxpRegistryStandard.cpp
  ptutil/dfxp/dfxpSession.cpp
  ptutil/dfxp/dfxpSet.cpp
  ptutil/dfxp/dfxpSpectrum.cpp
  ptutil/dfxp/dfxpUniversal.cpp
  ptutil/dfxSharedUtil/dfxSharedUtil.cpp
  ptutil/DspUtil/BinauralSync/BinauralSynGet.cpp
  ptutil/DspUtil/BinauralSync/BinauralSynInit.cpp
  ptutil/DspUtil/BinauralSync/BinauralSynProcess.cpp
  ptutil/DspUtil/BinauralSync/BinauralSynSet.cpp
  ptutil/DspUtil/GraphicEq/GraphicEqGet.cpp
  ptutil/DspUtil/GraphicEq/GraphicEqInitBands.cpp
  ptutil/DspUtil/GraphicEq/GraphicEqInit.cpp
  ptutil/DspUtil/GraphicEq/GraphicEqInitSections.cpp
  ptutil/DspUtil/GraphicEq/GraphicEqProcess.cpp
  ptutil/DspUtil/GraphicEq/GraphicEqSet.cpp
  ptutil/DspUtil/spectrum/spectrumGet.cpp
  ptutil/DspUtil/spectrum/spectrumInit.cpp
  ptutil/DspUtil/spectrum/spectrumMessageValues.cpp
  ptutil/DspUtil/spectrum/spectrumProcess.cpp
  ptutil/DspUtil/spectrum/spectrumReset.cpp
  ptutil/DspUtil/spectrum/spectrumSet.cpp
  ptutil/DspUtil/SurroundSyn/SurroundSynInit.cpp
  ptutil/DspUtil/SurroundSyn/SurroundSynProcess.cpp
  ptutil/Filt/Fil12But.cpp
  ptutil/Filt/FiltbiqdSos.cpp
  ptutil/Filt/FiltCalcBiqd.cpp
  ptutil/Filt/FiltCalcFilterResponse.cpp
  ptutil/Filt/Filtpoly.cpp
  ptutil/Filt/FiltRun.cpp
  ptutil/PRELST/Prelst.cpp
  ptutil/PWAV/PwavConvert.cpp
  ptutil/Qnt/Qnt2But.cpp
  ptutil/Qnt/Qnt.cpp
  ptutil/Qnt/QntitoBoostCut.cpp
  ptutil/Qnt/Qntitol.cpp
  ptutil/Qnt/Qntitor2.cpp
  ptutil/Qnt/Qntitor.cpp
  ptutil/Qnt/Qntrtoi.cpp
  ptutil/Qnt/Qntrtol.cpp
  ptutil/Qnt/Qntrtor.cpp
  ptutil/realSample/realSampleForceLegalValues.cpp
  ptutil/SOS/Sos.cpp
  ptutil/SOS/SosGet.cpp
  ptutil/SOS/SosProcess.cpp
  ptutil/SOS/SosSet.cpp
  ptutil/VALS/Valscfg.cpp
  ptutil/VALS/Vals.cpp
  ptutil/VALS/Valsfile.cpp
  ptutil/VALS/Valsget.cpp
  ptutil/VALS/Valsset.cpp
  ptutil/VALS/Valswarp.cpp
)
target_compile_definitions(dfxdsp PRIVATE ${FX_DSP_DEFINES})
target_include_directories(dfxdsp PRIVATE ${FX_DSP_INCLUDES})
target_include_directories(dfxdsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(dfxdsp PUBLIC fxptutil m)
if(FX_DSP_WARNINGS)
  target_compile_options(dfxdsp PRIVATE -Wall)
else()
  target_compile_options(dfxdsp PRIVATE -w)
endif()

# ---- harness -------------------------------------------------------------------------------
option(FX_DSP_BUILD_HARNESS "Build the golden-reference harness" ON)
if(FX_DSP_BUILD_HARNESS)
  add_executable(dfxdsp_harness ${FX_REPO_ROOT}/web/dsp-tutorial/tests/golden/harness.cpp)
  target_link_libraries(dfxdsp_harness PRIVATE dfxdsp)
endif()
