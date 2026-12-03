# paint.debian: build sem cmake/qmake. Usa o Qt6 do sistema (qt6-base-dev) ou,
# se ele não estiver instalado, os cabeçalhos extraídos em .build-deps
# (veja tools/fetch-build-deps.sh).
VERSION  := 1.1.1
ARCH     := $(shell dpkg --print-architecture)
TRIPLET  := $(shell gcc -print-multiarch)
LIBDIR   := /usr/lib/$(TRIPLET)
ifneq ($(wildcard /usr/include/$(TRIPLET)/qt6/QtWidgets),)
QTROOT   :=
else
QTROOT   := $(CURDIR)/.build-deps/root
endif
QTINC    := $(QTROOT)/usr/include/$(TRIPLET)/qt6
MOC      := $(QTROOT)/usr/lib/qt6/libexec/moc
MODULES  := Core Gui Widgets Concurrent Network PrintSupport
B        := build
CXXFLAGS ?= -O2 -g1
CXXFLAGS += -std=c++17 -fPIC -Wall -Wextra -Wno-unused-parameter -ftree-vectorize
CPPFLAGS += -DAPP_VERSION='"$(VERSION)"' -isystem $(QTINC) $(foreach m,$(MODULES),-isystem $(QTINC)/Qt$(m)) -Isrc -I$(B)
LIBS     := $(foreach m,$(MODULES),$(LIBDIR)/libQt6$(m).so.6) -pthread

SRCS := $(filter-out src/main.cpp,$(wildcard src/*.cpp))
HDRS := $(wildcard src/*.h)
MOCH := $(shell grep -l Q_OBJECT src/*.h 2>/dev/null)
MOCC := $(patsubst src/%.h,$(B)/moc_%.cpp,$(MOCH))
OBJS := $(patsubst src/%.cpp,$(B)/%.o,$(SRCS)) $(MOCC:.cpp=.o)
PCH  := $(B)/qt.h.gch

all: $(B)/paint-debian

$(B):
	@mkdir -p $(B)
$(PCH): src/qt.h | $(B)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) -x c++-header $< -o $@
$(B)/%.o: src/%.cpp $(HDRS) $(PCH)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) -include $(B)/qt.h -c $< -o $@
$(B)/moc_%.cpp: src/%.h | $(B)
	$(MOC) -I src $< -o $@
$(B)/moc_%.o: $(B)/moc_%.cpp $(HDRS) $(PCH)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) -include $(B)/qt.h -include src/$*.h -c $< -o $@
$(B)/qt.h: | $(B)
	ln -sf ../src/qt.h $@
$(OBJS) $(B)/main.o $(B)/tests.o: | $(B)/qt.h

$(B)/paint-debian: $(OBJS) $(B)/main.o
	$(CXX) $(LDFLAGS) $^ -o $@ $(LIBS)
$(B)/tests.o: tests/tests.cpp $(HDRS) $(PCH)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) -include $(B)/qt.h -c $< -o $@
$(B)/tests: $(OBJS) $(B)/tests.o
	$(CXX) $(LDFLAGS) $^ -o $@ $(LIBS)

check: $(B)/tests $(B)/paint-debian
	$(B)/tests
deb: $(B)/paint-debian
	VERSION=$(VERSION) ARCH=$(ARCH) packaging/build-deb.sh
clean:
	rm -rf $(B) dist
.PHONY: all check deb clean
.SECONDARY:
