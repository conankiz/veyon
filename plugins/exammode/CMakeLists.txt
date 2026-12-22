include(BuildVeyonPlugin)

build_veyon_plugin(exammode
	NAME ExamMode
	SOURCES
	ExamCountdown.cpp
	ExamCountdown.h
	ExamGuard.cpp
	ExamGuard.h
	ExamModeConfiguration.h
	ExamModeDialog.cpp
	ExamModeDialog.h
	ExamModeFeaturePlugin.cpp
	ExamModeFeaturePlugin.h
	ExamPlan.cpp
	ExamPlan.h
	ExamSession.cpp
	ExamSession.h
	exammode.qrc
	)

# windows.h must not leak into the other sources
set_source_files_properties(ExamCountdown.cpp ExamGuard.cpp PROPERTIES SKIP_UNITY_BUILD_INCLUSION TRUE)

if(WIN32)
	target_link_libraries(exammode PRIVATE dwmapi gdi32)
endif()
