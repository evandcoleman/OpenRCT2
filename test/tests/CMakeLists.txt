cmake_minimum_required(VERSION 3.20)
include(GoogleTest)

find_package(GTest REQUIRED)

file(CREATE_LINK "${CMAKE_CURRENT_LIST_DIR}/testdata" "${CMAKE_BINARY_DIR}/testdata" SYMBOLIC)
install(CODE "execute_process(COMMAND \"${CMAKE_COMMAND}\" -E create_symlink \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_DATADIR}/openrct2\" \"${CMAKE_BINARY_DIR}/data\")")

set(test_files
   "${CMAKE_CURRENT_SOURCE_DIR}/AssertHelpers.hpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/BitSetTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/CircularBuffer.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/CLITests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/CryptTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/Endianness.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/EnumMapTest.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/FormattingTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/ImageImporterTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/IniReaderTest.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/IniWriterTest.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/LanguagePackTest.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/LocalisationTest.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/MultiLaunch.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/NetworkTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/Pathfinding.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/Platform.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/PlayTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/ReplayTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/RideRatings.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/EntityImportTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/S6ImportExportTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/SawyerCodingTest.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/ScenarioPatcherTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/ScriptingTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/StringTest.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/TestData.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/TestData.h"
   "${CMAKE_CURRENT_SOURCE_DIR}/tests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/TileElements.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/TileElementsView.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/WidgetStateTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/ZooHeadlessTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooTestFixture.h"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooTestFixture.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ScriptedParkBuilderTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooSpeciesScenarioTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/HabitatScoreTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/SpeciesCompatibilityTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/BarrierStrengthTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/GateTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/DungTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/KeeperTendingTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/SlopedFenceTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/SimModuleTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/RideChoiceTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooFormatPinTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/CoreSeamTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/FakeEnclosureMapView.h"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/EnclosureDetectorTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/EnclosureRegistryTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooTestData.h"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/AnimalObjectTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooSpriteAnchorTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooSpriteRemapTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooFenceLookTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooAnimalFixture.h"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooAnimalFixture.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/AnimalTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/AnimalPlaceActionTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/AnimalFoodTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/AnimalRouteTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/EscapeTerrainTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZookeeperTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/GuestViewingTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/EnclosureChoiceTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/DonationTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooAttractionRatingTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooUpstreamParityTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/AwardSeamTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ObjectiveSeamTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ResearchSeamTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/AnimalResearchTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooObjectiveTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooAwardTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooSimPlayerTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooStarterScenarioTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooParkFileTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooSimTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooChoiceHarnessTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/BaseGraphicsTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/WelfareTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/AnimalNeedsTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/PlacementCheckTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/EnclosureSummaryTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooRideGateTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooRidesOffTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooEditorResearchTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooEditorObjectiveTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooMultiplayerTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooLegacyImportTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooParkChunks.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooTitleTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/LifecycleRulesTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/LifecycleTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/BreedingTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/TradeTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/ZooLifecycleHarnessTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/AnimalLifeSummaryTests.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/CareRulesTests.cpp")

add_executable(OpenRCT2Tests ${test_files})
add_executable(OpenRCT2::OpenRCT2Tests ALIAS OpenRCT2Tests)

target_link_libraries(OpenRCT2Tests GTest::gtest GTest::gtest_main libopenrct2)
target_include_directories(OpenRCT2Tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../src")
# Zoo tests read committed art-pipeline output straight from the source tree.
target_compile_definitions(
    OpenRCT2Tests PRIVATE ZOO_SOURCE_DATA_DIR="${CMAKE_SOURCE_DIR}/data/zoo"
    ZOO_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/testdata/zoo")
set_target_properties(OpenRCT2Tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
gtest_discover_tests(OpenRCT2Tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    DISCOVERY_MODE PRE_TEST)

