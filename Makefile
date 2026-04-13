include $(TOPDIR)/rules.mk

PKG_NAME:=me-proxy
PKG_VERSION:=1.0
PKG_RELEASE:=1

PKG_SOURCE_DIR:=./src

include $(INCLUDE_DIR)/package.mk

define Package/me-proxy
  SECTION:=net
  CATEGORY:=Network
  TITLE:=OMCI ME Proxy Stack
  DEPENDS:=+libubus +libubox +liblua +libblobmsg-json
endef

define Package/me-33000-mesh
  SECTION:=net
  CATEGORY:=Network
  TITLE:=OMCI ME 33000 Mesh Plugin
  DEPENDS:=me-proxy
endef

define Package/me-33100-robot
  SECTION:=net
  CATEGORY:=Network
  TITLE:=OMCI ME 33100 Robot Plugin
  DEPENDS:=me-proxy
endef

define Build/Compile
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) \
		-o $(PKG_BUILD_DIR)/me_proxy $(PKG_BUILD_DIR)/me_proxy.c \
		-llua -lubus -lubox -lblobmsg_json
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) \
		-o $(PKG_BUILD_DIR)/omci_app $(PKG_BUILD_DIR)/omci_app.c \
		-lubus -lubox -lblobmsg_json
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) \
		-o $(PKG_BUILD_DIR)/omci_pkt $(PKG_BUILD_DIR)/omci_pkt.c
endef

define Package/me-proxy/install
	$(INSTALL_DIR) $(1)/usr/bin
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/me_proxy $(1)/usr/bin/
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/omci_app $(1)/usr/bin/
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/omci_pkt $(1)/usr/bin/
	$(INSTALL_DIR) $(1)/etc/init.d
	$(INSTALL_BIN) ./files/me_proxy.init $(1)/etc/init.d/me_proxy
endef

define Package/me-33000-mesh/install
	$(INSTALL_DIR) $(1)/etc/omci/plugins
	$(INSTALL_DATA) ./etc/omci/plugins/mesh_control.lua $(1)/etc/omci/plugins/
endef

define Package/me-33100-robot/install
	$(INSTALL_DIR) $(1)/etc/omci/plugins
	$(INSTALL_DATA) ./etc/omci/plugins/robot_manager.lua $(1)/etc/omci/plugins/
endef

define Package/me-33000-mesh/postinst
#!/bin/sh
PID=$$(pgrep -f me_proxy | head -n 1)
if [ -n "$$PID" ]; then
    kill -1 $$PID
    echo "Sent SIGHUP to me_proxy (PID: $$PID)"
else
    echo "me_proxy pid not found, check ps output:"
fi
exit 0
endef

define Package/me-33100-robot/postinst
#!/bin/sh
PID=$$(pgrep -f me_proxy | head -n 1)
if [ -n "$$PID" ]; then
    kill -1 $$PID
    echo "Sent SIGHUP to me_proxy (PID: $$PID)"
else
    echo "me_proxy pid not found, check ps output:"
fi
exit 0
endef

$(eval $(call BuildPackage,me-proxy))
$(eval $(call BuildPackage,me-33000-mesh))
$(eval $(call BuildPackage,me-33100-robot))
