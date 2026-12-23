cmake_minimum_required(VERSION 3.21)

project(LaudoViewer VERSION 0.52.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(LAUDO_BUILD_TESTS "Compila o teste de interface (Qt Test)" ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent Sql OpenGL Network)
find_package(DCMTK CONFIG REQUIRED)
find_package(OpenJPEG CONFIG REQUIRED)
find_package(ZLIB REQUIRED)

set(CORE_SOURCES
    src/core/Vec3.h
    src/core/DicomModel.h
    src/core/DicomUtils.h        src/core/DicomUtils.cpp
    src/core/DicomIndexer.h      src/core/DicomIndexer.cpp
    src/core/ImageLoader.h       src/core/ImageLoader.cpp
    src/core/ImageCache.h        src/core/ImageCache.cpp
    src/core/Render.h            src/core/Render.cpp
    src/core/WindowPresets.h
    src/core/HangingProtocol.h   src/core/HangingProtocol.cpp
    src/core/Settings.h          src/core/Settings.cpp
    src/core/StudyDatabase.h     src/core/StudyDatabase.cpp
    src/core/DicomNetwork.h      src/core/DicomNetwork.cpp
    src/core/Anonymizer.h        src/core/Anonymizer.cpp
    src/core/MediaExporter.h     src/core/MediaExporter.cpp
    src/core/Mpr.h               src/core/Mpr.cpp
    src/core/EnhancedFrames.h    src/core/EnhancedFrames.cpp
    src/core/VolumeRender.h      src/core/VolumeRender.cpp
    src/core/GpuVolumeRender.h   src/core/GpuVolumeRender.cpp
    src/core/Jpeg2000.h          src/core/Jpeg2000.cpp
    src/core/MrMetadata.h        src/core/MrMetadata.cpp
    src/core/DerivedImages.h     src/core/DerivedImages.cpp
    src/core/Diffusion.h         src/core/Diffusion.cpp
    src/core/Perfusion.h         src/core/Perfusion.cpp
    src/core/ZipArchive.h        src/core/ZipArchive.cpp
    src/core/LiverVolumetry.h    src/core/LiverVolumetry.cpp
    src/core/LesionMeasure.h     src/core/LesionMeasure.cpp
    src/core/ViewProtocol.h      src/core/ViewProtocol.cpp
    src/core/Vertebrae.h src/core/Vertebrae.cpp
    src/core/RecentStudies.h src/core/RecentStudies.cpp src/core/SeriesSearch.h src/core/SeriesSearch.cpp src/core/Subtraction.h src/core/Subtraction.cpp src/core/OverlayTags.h src/core/OverlayTags.cpp src/core/Calculators.h src/core/Calculators.cpp src/core/CurvedMpr.h src/core/CurvedMpr.cpp src/core/Report.h src/core/Report.cpp src/core/DisplayOrientation.h src/core/DisplayOrientation.cpp src/core/StudyLayout.h src/core/StudyLayout.cpp src/core/Session.h src/core/Session.cpp src/core/Recist.h src/core/Recist.cpp src/core/ProfileAlign.h src/core/ProfileAlign.cpp src/core/OrganVolumetry.h src/core/OrganVolumetry.cpp src/core/MeasureMatch.h src/core/MeasureMatch.cpp src/core/VideoWriter.h src/core/VideoWriter.cpp src/core/SeriesSplit.h src/core/SeriesSplit.cpp src/core/GuidedMeasure.h src/core/GuidedMeasure.cpp src/core/HeadAlign.h src/core/HeadAlign.cpp src/core/Updater.h src/core/Updater.cpp
    src/ui/SettingsDialog.h      src/ui/SettingsDialog.cpp
    src/ui/Icons.h               src/ui/Icons.cpp
    src/ui/LayoutPicker.h        src/ui/LayoutPicker.cpp
    src/ui/ShortcutDialog.h      src/ui/ShortcutDialog.cpp
    src/ui/StudyBrowser.h        src/ui/StudyBrowser.cpp
    src/ui/Volume3DWindow.h      src/ui/Volume3DWindow.cpp
    src/ui/EnhancementCurveDialog.h src/ui/EnhancementCurveDialog.cpp
    src/ui/LiverVolumetryDialog.h src/ui/LiverVolumetryDialog.cpp
    src/ui/ToolbarDialog.h src/ui/ToolbarDialog.cpp
    src/ui/KeyImages.h src/ui/KeyImages.cpp
    src/ui/LicenseDialog.h src/ui/LicenseDialog.cpp
    src/ui/WelcomePage.h src/ui/WelcomePage.cpp src/ui/OverlayLayout.h src/ui/OverlayLayout.cpp src/ui/CalculatorDialog.h src/ui/CalculatorDialog.cpp src/ui/ReportEditor.h src/ui/ReportEditor.cpp src/ui/RoiDialog.h src/ui/RoiDialog.cpp src/ui/RecistDialog.h src/ui/RecistDialog.cpp src/ui/VideoDialog.h src/ui/VideoDialog.cpp src/ui/GuidedMeasureDialog.h src/ui/GuidedMeasureDialog.cpp src/ui/SubtractionDialog.h src/ui/SubtractionDialog.cpp
    src/ui/ProtocolDialog.h src/ui/ProtocolDialog.cpp
    src/ui/MeasurementPanel.h    src/ui/MeasurementPanel.cpp
    src/ui/Measurement.h         src/ui/Measurement.cpp
    src/ui/Viewport.h            src/ui/Viewport.cpp
    src/ui/SeriesBrowser.h       src/ui/SeriesBrowser.cpp
    src/ui/TagDialog.h           src/ui/TagDialog.cpp
    src/ui/MainWindow.h          src/ui/MainWindow.cpp
)

# Licenças: assinatura EdDSA (Monocypher) e verificação; só QtCore (usada também pelo gerenciador de licenças)
add_library(laudo_license STATIC
    third_party/monocypher/monocypher.c third_party/monocypher/monocypher.h
    src/core/License.h src/core/License.cpp src/core/LicensePublicKey.h)
target_include_directories(laudo_license PUBLIC src PRIVATE third_party/monocypher)
target_link_libraries(laudo_license PUBLIC Qt6::Core)
if(MSVC)
    target_compile_options(laudo_license PRIVATE /utf-8)
endif()

# Biblioteca interna: usada pelo executável e pelos testes
add_library(laudo_core STATIC ${CORE_SOURCES})
target_include_directories(laudo_core PUBLIC src)
target_link_libraries(laudo_core PUBLIC laudo_license Qt6::Widgets Qt6::Concurrent Qt6::Sql Qt6::OpenGL Qt6::Network DCMTK::DCMTK openjp2 ZLIB::ZLIB)
target_include_directories(laudo_core PRIVATE ${OPENJPEG_INCLUDE_DIRS})
if(WIN32)
    # MP4 (H.264) pelo Media Foundation do Windows
    target_link_libraries(laudo_core PUBLIC mfplat mfreadwrite mfuuid ole32)
endif()
if(MSVC)
    target_compile_options(laudo_core PUBLIC /utf-8 /W3)
    target_compile_definitions(laudo_core PUBLIC NOMINMAX _USE_MATH_DEFINES)
else()
    target_compile_options(laudo_core PRIVATE -Wall -Wextra)
endif()

# data da versão (Ajuda › Sobre), gravada ao configurar
string(TIMESTAMP LV_BUILD_DATE "%d/%m/%Y")
set_source_files_properties(src/ui/MainWindow.cpp PROPERTIES COMPILE_DEFINITIONS "LV_BUILD_DATE=\"${LV_BUILD_DATE}\"")

add_executable(LaudoViewer WIN32 src/main.cpp src/app/CrashLog.h src/app/CrashLog.cpp)
target_link_libraries(LaudoViewer PRIVATE laudo_core)
qt_add_resources(LaudoViewer "app_icon" PREFIX "/" BASE resources FILES resources/laudoviewer.png)
target_compile_definitions(LaudoViewer PRIVATE LV_VERSION="${PROJECT_VERSION}")
if(WIN32)
    configure_file(resources/laudoviewer.rc.in ${CMAKE_CURRENT_BINARY_DIR}/laudoviewer.rc @ONLY)
    target_sources(LaudoViewer PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/laudoviewer.rc)
endif()
if(MSVC)
    # símbolos (PDB) também no Release, para o erro.txt mostrar as funções da pilha
    target_compile_options(laudo_core PUBLIC $<$<CONFIG:Release>:/Zi>)
    target_link_options(LaudoViewer PRIVATE $<$<CONFIG:Release>:/DEBUG /OPT:REF /OPT:ICF>)
    target_link_libraries(LaudoViewer PRIVATE dbghelp)
endif()

# Gerenciador de licenças (ferramenta do autor; não vai no instalador)
add_library(laudo_license_manager STATIC src/licenses/LicenseManagerWindow.h src/licenses/LicenseManagerWindow.cpp)
target_link_libraries(laudo_license_manager PUBLIC laudo_license Qt6::Widgets)
add_executable(LaudoViewerLicencas WIN32 src/licenses/main.cpp)
target_link_libraries(LaudoViewerLicencas PRIVATE laudo_license_manager)
if(MSVC)
    target_compile_options(laudo_license_manager PUBLIC /utf-8)
endif()
if(WIN32)
    configure_file(resources/licencas.rc.in ${CMAKE_CURRENT_BINARY_DIR}/licencas.rc @ONLY)
    target_sources(LaudoViewerLicencas PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/licencas.rc)
endif()

if(LAUDO_BUILD_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    add_executable(ui_smoke tests/ui_smoke.cpp)
    target_link_libraries(ui_smoke PRIVATE laudo_core Qt6::Test)
    add_test(NAME ui_smoke COMMAND ui_smoke)
    add_executable(hanging_test tests/hanging_test.cpp tests/TestDicom.h)
    target_link_libraries(hanging_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME hanging_test COMMAND hanging_test)
    add_executable(features_test tests/features_test.cpp tests/TestDicom.h)
    target_link_libraries(features_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME features_test COMMAND features_test)
    add_executable(update_test tests/update_test.cpp)
    target_link_libraries(update_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME update_test COMMAND update_test)
    add_executable(mpr_test tests/mpr_test.cpp tests/TestDicom.h)
    target_link_libraries(mpr_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME mpr_test COMMAND mpr_test)
    add_executable(library_test tests/library_test.cpp tests/TestDicom.h)
    target_link_libraries(library_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME library_test COMMAND library_test)
    add_executable(enhanced_test tests/enhanced_test.cpp)
    target_link_libraries(enhanced_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME enhanced_test COMMAND enhanced_test)
    add_executable(jpeg2000_test tests/jpeg2000_test.cpp)
    target_link_libraries(jpeg2000_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME jpeg2000_test COMMAND jpeg2000_test)
    add_executable(mr_test tests/mr_test.cpp tests/TestDicom.h)
    target_link_libraries(mr_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME mr_test COMMAND mr_test)
    add_executable(zip_test tests/zip_test.cpp tests/TestDicom.h)
    target_link_libraries(zip_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME zip_test COMMAND zip_test)
    add_executable(liver_test tests/liver_test.cpp tests/TestDicom.h)
    target_link_libraries(liver_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME liver_test COMMAND liver_test)
    add_executable(lesion_test tests/lesion_test.cpp tests/TestDicom.h)
    target_link_libraries(lesion_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME lesion_test COMMAND lesion_test)
    add_executable(protocol_test tests/protocol_test.cpp tests/TestDicom.h)
    target_link_libraries(protocol_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME protocol_test COMMAND protocol_test)
    add_executable(vertebra_test tests/vertebra_test.cpp tests/TestDicom.h)
    target_link_libraries(vertebra_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME vertebra_test COMMAND vertebra_test)
    add_executable(license_test tests/license_test.cpp)
    target_link_libraries(license_test PRIVATE laudo_core laudo_license_manager Qt6::Test)
    target_include_directories(license_test PRIVATE third_party/monocypher)
    target_compile_definitions(license_test PRIVATE LV_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME license_test COMMAND license_test)
    add_executable(calc_test tests/calc_test.cpp)
    target_link_libraries(calc_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME calc_test COMMAND calc_test)
    add_executable(recist_test tests/recist_test.cpp)
    target_link_libraries(recist_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME recist_test COMMAND recist_test)
    add_executable(video_test tests/video_test.cpp)
    target_link_libraries(video_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME video_test COMMAND video_test)
    set_tests_properties(video_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(report_test tests/report_test.cpp)
    target_link_libraries(report_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME report_test COMMAND report_test)
    set_tests_properties(report_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(interface_test tests/interface_test.cpp tests/TestDicom.h)
    target_link_libraries(interface_test PRIVATE laudo_core Qt6::Test)
    add_test(NAME interface_test COMMAND interface_test)
endif()

# Instalação / implantação no Windows (copia DLLs do Qt com windeployqt)
install(TARGETS LaudoViewer RUNTIME DESTINATION .)
if(COMMAND qt_generate_deploy_app_script AND Qt6_VERSION VERSION_GREATER_EQUAL 6.5)
    qt_generate_deploy_app_script(
        TARGET LaudoViewer
        OUTPUT_SCRIPT deploy_script
        NO_UNSUPPORTED_PLATFORM_ERROR)
    install(SCRIPT ${deploy_script})
endif()
