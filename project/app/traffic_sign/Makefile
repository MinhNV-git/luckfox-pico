ifneq ($(MAKECMDGOALS),test)
ifeq ($(APP_PARAM), )
    APP_PARAM:=../Makefile.param
    include $(APP_PARAM)
endif
endif

export LC_ALL=C
SHELL:=/bin/bash

CURRENT_DIR := $(shell pwd)
PKG_NAME := traffic_sign
PKG_BIN ?= out
MEDIA := $(RK_APP_MEDIA_INCLUDE_PATH)
# the SDK ships the NPU header only inside this sample
RKNN_INC := $(CURRENT_DIR)/../rk_smart_door/smart_door/common/face/algo

CXXFLAGS_APP := -O2 -Wall -std=c++11 -DUAPI2 \
	-I$(MEDIA) -I$(MEDIA)/rga -isystem $(MEDIA)/rkaiq \
	$(addprefix -isystem $(MEDIA)/rkaiq/,uAPI2 common xcore algos iq_parser iq_parser_v2 smartIr) \
	-I$(RKNN_INC)
LDFLAGS_APP := -L$(RK_APP_MEDIA_LIBS_PATH) -Wl,-rpath-link,$(RK_APP_MEDIA_LIBS_PATH) \
	-Wl,--gc-sections -Wl,--as-needed \
	-lrockit -lrockchip_mpp -lrkaiq -lrga -lrknnmrt -lpthread -lm

ifneq (, $(filter TRAFFIC_SIGN, $(RK_APP_TYPE)))
PKG_TARGET := traffic_sign-build
endif

all: $(PKG_TARGET)
	@echo "build $(PKG_NAME) done"

traffic_sign-build:
	@rm -rf $(PKG_BIN); mkdir -p $(PKG_BIN)/bin $(PKG_BIN)/share/$(PKG_NAME)
	$(RK_APP_CROSS)-g++ $(RK_APP_OPTS) $(RK_APP_CROSS_CFLAGS) $(CXXFLAGS_APP) \
		src/main.cpp src/yolo_decode.cpp -o $(PKG_BIN)/bin/$(PKG_NAME) $(LDFLAGS_APP)
	$(RK_APP_CROSS)-strip $(PKG_BIN)/bin/$(PKG_NAME)
	cp model/signs_416.rknn $(PKG_BIN)/share/$(PKG_NAME)/signs.rknn
	cp model/labels.txt $(PKG_BIN)/share/$(PKG_NAME)/
	$(call MAROC_COPY_PKG_TO_APP_OUTPUT, $(RK_APP_OUTPUT), $(PKG_BIN))

test:
	@mkdir -p $(PKG_BIN)
	g++ -O1 -g -Wall -Wextra -std=c++11 -fsanitize=address,undefined \
		test/test_decode.cpp src/yolo_decode.cpp -o $(PKG_BIN)/test_decode
	./$(PKG_BIN)/test_decode

clean:
	@rm -rf $(PKG_BIN)

distclean: clean

info:
	@echo -e "RK_APP_TYPE=TRAFFIC_SIGN"

.PHONY: all test clean distclean info traffic_sign-build
