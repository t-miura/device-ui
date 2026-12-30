# Include Portduino native framework
message(STATUS "Fetching Portduino ...")
FetchContent_Declare(
    Portduino
    GIT_REPOSITORY "https://github.com/mverch67/framework-portduino"
    # renovate: datasource=git-refs depName=mverch67/framework-portduino packageName=https://github.com/mverch67/framework-portduino gitBranch=master
    GIT_TAG  "ce0ed7e9c62f3082b30ee9a5c369f30c1e55194a"
)
FetchContent_MakeAvailable(Portduino)
target_sources(Portduino PRIVATE
    ${portduino_SOURCE_DIR}/cores/portduino/PortduinoGPIO.cpp
    ${portduino_SOURCE_DIR}/cores/portduino/logging.cpp
    ${portduino_SOURCE_DIR}/cores/portduino/FS/FS.cpp
    ${portduino_SOURCE_DIR}/cores/portduino/FS/PortduinoFS.cpp
    ${portduino_SOURCE_DIR}/cores/portduino/FS/vfs_api.cpp
)
# framework-portduino lists both SimHardwareI2C.cpp and LinuxHardwareI2C.cpp,
# which both define arduino::Wire. Keep LinuxHardwareI2C (matching Wire.h) and
# link libi2c for i2c_smbus_write_quick.
get_target_property(_portduino_sources Portduino SOURCES)
if(_portduino_sources)
    list(FILTER _portduino_sources EXCLUDE REGEX "SimHardwareI2C\\.(cpp|h)$")
    set_target_properties(Portduino PROPERTIES SOURCES "${_portduino_sources}")
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_library(I2C_LIBRARY i2c REQUIRED)
    target_link_libraries(Portduino PUBLIC ${I2C_LIBRARY})
endif()
include_directories(${portduino_SOURCE_DIR}/cores/portduino)
include_directories(${portduino_SOURCE_DIR}/cores/portduino/FS)
include_directories(${portduino_SOURCE_DIR}/cores/arduino)
include_directories(${portduino_SOURCE_DIR}/libraries/SPI/src)
include_directories(${portduino_SOURCE_DIR}/libraries/Wire/src)
include_directories(${portduino_SOURCE_DIR}/libraries/WiFi/src)
include_directories(${portduino_SOURCE_DIR}/ArduinoCore-API/api)

# Specify source files for Portduino
file(GLOB_RECURSE PORTDUINO_SOURCES
    ${portduino_SOURCE_DIR}/cores/portduino/*.c*
    ${portduino_SOURCE_DIR}/cores/portduino/linux/*.c*
    ${portduino_SOURCE_DIR}/cores/portduino/linux/gpio/*.c*
    ${portduino_SOURCE_DIR}/cores/portduino/FS/*.c*
    ${portduino_SOURCE_DIR}/cores/portduino/simulated/*.c*
    ${portduino_SOURCE_DIR}/cores/arduino/*.c*
    ${portduino_SOURCE_DIR}/ArduinoCore-API/api/*.c*
)
