/*
 * me_proxy.c - A dynamic OMCI Managed Entity proxy daemon
 * * Copyright (c) 2026 Dong Yuan, Shih <daneshih1125@gmail.com>
 * * This software is released under the MIT License.
 * https://opensource.org/licenses/MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <lua.h>
#include <lualib.h>
#include <lauxlib.h>
#include <libubus.h>
#include <libubox/uloop.h>
#include <libubox/blobmsg_json.h>

#define PLUGIN_DIR "/etc/omci/plugins"

static struct ubus_context *g_ctx = NULL;
static lua_State *g_L = NULL;

static int lua_me_on_action(lua_State *L) {
	luaL_checktype(L, 1, LUA_TTABLE);
	luaL_checkstring(L, 2);
	luaL_checktype(L, 3, LUA_TFUNCTION);

	const char *action_type = lua_tostring(L, lua_upvalueindex(1));
	const char *attr_name = lua_tostring(L, 2);

	char key[64];
	snprintf(key, sizeof(key), "%s_%s", action_type, attr_name);

	lua_getfield(L, 1, "_callbacks");
	if (lua_isnil(L, -1)) {
		lua_pop(L, 1);
		lua_newtable(L);
		lua_pushvalue(L, -1);
		lua_setfield(L, 1, "_callbacks");
	}

	lua_pushstring(L, key);
	lua_pushvalue(L, 3); // copy callback function
	lua_settable(L, -3);

	return 0;
}

static int lua_omci_me_create(lua_State *L) {
	int class_id = luaL_checkint(L, 1);
	luaL_checktype(L, 2, LUA_TTABLE);
	int top = lua_gettop(L);

	printf("[C-Internal] Register ME Handler: %d\n", class_id);

	lua_newtable(L);

	lua_pushinteger(L, class_id);
	lua_setfield(L, -2, "class_id");

	lua_pushvalue(L, 2);
	lua_setfield(L, -2, "schema");

	if (top >= 3) {
		luaL_checktype(L, 3, LUA_TTABLE);
		lua_pushvalue(L, 3);
		lua_setfield(L, -2, "valid_instances");
	}


	lua_pushstring(L, "get");
	lua_pushcclosure(L, lua_me_on_action, 1);
	lua_setfield(L, -2, "on_get");

	lua_pushstring(L, "set");
	lua_pushcclosure(L, lua_me_on_action, 1);
	lua_setfield(L, -2, "on_set");

	lua_getglobal(L, "omci_handlers");
	lua_pushinteger(L, class_id);
	lua_pushvalue(L, -3);
	lua_settable(L, -3);
	lua_pop(L, 1);

	return 1;
}

enum { INFO_ID, __INFO_MAX };
static const struct blobmsg_policy info_policy[__INFO_MAX] = {
	[INFO_ID] = { .name = "class_id", .type = BLOBMSG_TYPE_INT32 },
};

/**
 * ubus call omci.me_proxy info '{"class_id":33100}'
 */
static int omci_info_cb(struct ubus_context *ctx, struct ubus_object *obj,
                        struct ubus_request_data *req, const char *method,
                        struct blob_attr *msg)
{
	struct blob_attr *tb[__INFO_MAX];
	blobmsg_parse(info_policy, __INFO_MAX, tb, blobmsg_data(msg), blobmsg_len(msg));

	if (!tb[INFO_ID]) return UBUS_STATUS_INVALID_ARGUMENT;
	int class_id = blobmsg_get_u32(tb[INFO_ID]);

	static struct blob_buf b;
	blob_buf_init(&b, 0);

	lua_getglobal(g_L, "omci_handlers");
	lua_pushinteger(g_L, class_id);
	lua_gettable(g_L, -2);

	if (lua_istable(g_L, -1)) {
		blobmsg_add_u32(&b, "class_id", class_id);
		void *inst_t = blobmsg_open_table(&b, "instances");

		lua_getfield(g_L, -1, "db");
		if (lua_istable(g_L, -1)) {
			lua_pushnil(g_L);
			while (lua_next(g_L, -2) != 0) {
				lua_pushvalue(g_L, -2);
				char inst_str[16];
				snprintf(inst_str, sizeof(inst_str), "%d", (int)lua_tonumber(g_L, -1));
				lua_pop(g_L, 1);
				void *data_t = blobmsg_open_table(&b, inst_str);

				if (lua_istable(g_L, -1)) {
					lua_pushnil(g_L);
					while (lua_next(g_L, -2) != 0) {
						lua_pushvalue(g_L, -2);
						const char *attr = lua_tostring(g_L, -1);
						if (lua_isnumber(g_L, -2))
							blobmsg_add_u32(&b, attr, lua_tointeger(g_L, -2));
						else if (lua_isstring(g_L, -2))
							blobmsg_add_string(&b, attr, lua_tostring(g_L, -2));
						lua_pop(g_L, 2);
					}
				}
				blobmsg_close_table(&b, data_t);
				lua_pop(g_L, 1);
			}
		}
		lua_pop(g_L, 1); // pop db
		blobmsg_close_table(&b, inst_t);
	}


	lua_pop(g_L, 2); // pop me_obj, handlers
	ubus_send_reply(ctx, req, b.head);
	return 0;
}

static const struct luaL_Reg me_proxy_lib[] = {
	{"omcime", lua_omci_me_create},
	{NULL, NULL}
};

/**
 * init me_proxy module (Lua 5.1)
 */
void init_lua_env() {
	if (g_L) return;
	g_L = lua_open();
	luaL_openlibs(g_L);

	lua_newtable(g_L);
	lua_setglobal(g_L, "omci_handlers");

	// Lua 5.1 module name as me_proxy
	luaL_register(g_L, "me_proxy", me_proxy_lib);
	lua_pushinteger(g_L, 0);
	lua_setfield(g_L, -2, "SUCCESS");
	lua_pushinteger(g_L, 9);
	lua_setfield(g_L, -2, "ATTR_ERROR");
	lua_pushinteger(g_L, 4);
	lua_setfield(g_L, -2, "UNKNOWN_ME");

	// Lua package
	lua_getglobal(g_L, "package");
	lua_getfield(g_L, -1, "loaded");
	lua_getglobal(g_L, "me_proxy");
	lua_setfield(g_L, -2, "me_proxy");
	lua_pop(g_L, 2);
}

/**
 * scan dir and load lua plugin
 */
int load_lua_handler(const char *path) {
	DIR *dir = opendir(path);
	if (!dir) {
		perror("[Error] could not open dir");
		return -1;
	}

	struct dirent *entry;
	char *p = NULL;
	while ((entry = readdir(dir)) != NULL) {
		if ((p = strstr(entry->d_name, ".lua")) && strlen(p) == 4) {
			char full_path[512];
			snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);

			printf("[Loader] Add: %s\n", full_path);
			if (luaL_dofile(g_L, full_path) != 0) {
				fprintf(stderr, "[Error] Add %s failed: %s\n", entry->d_name, lua_tostring(g_L, -1));
				lua_pop(g_L, 1);
			}
		}
	}
	closedir(dir);
	return 0;
}

static int omci_list_cb(struct ubus_context *ctx, struct ubus_object *obj,
                        struct ubus_request_data *req, const char *method,
                        struct blob_attr *msg)
{
	static struct blob_buf b;
	blob_buf_init(&b, 0);
	void *a = blobmsg_open_array(&b, "handlers");

	lua_getglobal(g_L, "omci_handlers");
	if (lua_istable(g_L, -1)) {
		lua_pushnil(g_L);
		while (lua_next(g_L, -2) != 0) {
			if (lua_isnumber(g_L, -2)) {
				int cid = lua_tointeger(g_L, -2);
				blobmsg_add_u32(&b, NULL, cid);
			}
			lua_pop(g_L, 1);
		}
	}
	lua_pop(g_L, 1);

	blobmsg_close_array(&b, a);
	ubus_send_reply(ctx, req, b.head);
	return 0;
}

const char* get_attr_name_by_index(lua_State *L, int schema_idx, int bit_pos) {
	// bit_pos 0 (0x8000) -> Lua index 1
	// bit_pos 1 (0x4000) -> Lua index 2
	int lua_idx = bit_pos + 1;

	lua_rawgeti(L, schema_idx, lua_idx);

	if (lua_istable(L, -1)) {
		lua_getfield(L, -1, "name");
		if (lua_isstring(L, -1)) {
			const char *name = lua_tostring(L, -1);
			return name;
		}
		lua_pop(L, 1);
	}

	lua_pop(L, 1); // pop schema[lua_idx]
	return NULL;
}

enum { SET_CID, SET_IID, SET_MASK, SET_DATA, __SET_MAX };
static const struct blobmsg_policy set_policy[__SET_MAX] = {
	[SET_CID]  = { .name = "class_id",  .type = BLOBMSG_TYPE_INT32 },
	[SET_IID]  = { .name = "inst_id",   .type = BLOBMSG_TYPE_INT32 },
	[SET_MASK] = { .name = "attr_mask", .type = BLOBMSG_TYPE_STRING },
	[SET_DATA] = { .name = "attr_data", .type = BLOBMSG_TYPE_STRING },
};

/**
 * ubus call omci.me_proxy set '{"class_id":33100, "inst_id":257, "attr_mask":"8000", "attr_data":"01"}'
 */
static int omci_set_cb(struct ubus_context *ctx, struct ubus_object *obj,
                       struct ubus_request_data *req, const char *method,
                       struct blob_attr *msg)
{
	struct blob_attr *tb[__SET_MAX];
	blobmsg_parse(set_policy, __SET_MAX, tb, blobmsg_data(msg), blobmsg_len(msg));

	if (!tb[SET_CID] || !tb[SET_IID] || !tb[SET_MASK]) return UBUS_STATUS_INVALID_ARGUMENT;

	int cid = blobmsg_get_u32(tb[SET_CID]);
	int iid = blobmsg_get_u32(tb[SET_IID]);
	uint16_t mask = (uint16_t)strtoul(blobmsg_get_string(tb[SET_MASK]), NULL, 16);
	static struct blob_buf b;
	int result = 0;

	blob_buf_init(&b, 0);

	lua_getglobal(g_L, "omci_handlers");
	lua_pushinteger(g_L, cid);
	lua_gettable(g_L, -2); // Stack: [handlers, me_obj]
			       //
	int me_obj_idx = lua_gettop(g_L);

	if (!lua_istable(g_L, -1)) {
		result = 4; // Unknown managed entity
		goto reply;
	}

	lua_getfield(g_L, me_obj_idx, "schema");
	int schema_idx = lua_gettop(g_L);

	for (int i = 0; i < 16; i++) {
		uint16_t bit = (0x8000 >> i);
		if (mask & bit) {
			const char *attr_name = get_attr_name_by_index(g_L, schema_idx, i);
			if (attr_name) {
				lua_getfield(g_L, me_obj_idx, "_callbacks");
				if (lua_istable(g_L, -1)) {
					char cb_key[64];
					snprintf(cb_key, sizeof(cb_key), "set_%s", attr_name);
					lua_getfield(g_L, -1, cb_key);

					if (lua_isfunction(g_L, -1)) {
						lua_pushinteger(g_L, iid);
						lua_pushstring(g_L, blobmsg_get_string(tb[SET_DATA]));
						if (lua_pcall(g_L, 2, 1, 0) == 0) {
							if (lua_isnumber(g_L, -1)) {
								result = lua_tointeger(g_L, -1);
							}
							lua_pop(g_L, 1);
						} else {
							result = 9; // Attribute error
							lua_pop(g_L, 1);
						}
						lua_pop(g_L, 1);
					}
					lua_pop(g_L, 1);
				}
				lua_settop(g_L, schema_idx);
			}
		}
	}

reply:
	blobmsg_add_u32(&b, "result", result);
	ubus_send_reply(ctx, req, b.head);
	lua_settop(g_L, 0);
	return 0;
}

enum { GET_CID, GET_IID, GET_MASK, __GET_MAX };
static const struct blobmsg_policy get_policy[__GET_MAX] = {
	[GET_CID]  = { .name = "class_id",  .type = BLOBMSG_TYPE_INT32 },
	[GET_IID]  = { .name = "inst_id",   .type = BLOBMSG_TYPE_INT32 },
	[GET_MASK] = { .name = "attr_mask", .type = BLOBMSG_TYPE_STRING },
};

static int omci_get_cb(struct ubus_context *ctx, struct ubus_object *obj,
                       struct ubus_request_data *req, const char *method,
                       struct blob_attr *msg)
{
	struct blob_attr *tb[__GET_MAX];
	blobmsg_parse(get_policy, __GET_MAX, tb, blobmsg_data(msg), blobmsg_len(msg));

	if (!tb[GET_CID] || !tb[GET_IID] || !tb[GET_MASK]) return UBUS_STATUS_INVALID_ARGUMENT;

	int cid = blobmsg_get_u32(tb[GET_CID]);
	int iid = blobmsg_get_u32(tb[GET_IID]);
	uint16_t mask = (uint16_t)strtoul(blobmsg_get_string(tb[GET_MASK]), NULL, 16);

	static struct blob_buf b;
	blob_buf_init(&b, 0);
	int result = 0;
	char attr_val[256] = {0};
	char *p = NULL;

	lua_getglobal(g_L, "omci_handlers");
	lua_pushinteger(g_L, cid);
	lua_gettable(g_L, -2);
	if (!lua_istable(g_L, -1)) {
		result = 4; // Unknown managed entity
		goto reply;
	}

	int me_obj_idx = lua_gettop(g_L);

	lua_getfield(g_L, me_obj_idx, "db");
	lua_pushinteger(g_L, iid);
	lua_gettable(g_L, -2);
	if (lua_isnil(g_L, -1)) {
		result = 5; // Unknown instance
		goto reply;
	}
	lua_pop(g_L, 2);

	lua_getfield(g_L, me_obj_idx, "schema");
	int schema_idx = lua_gettop(g_L);

	p = attr_val;
	for (int i = 0; i < 16; i++) {
		uint16_t bit = (0x8000 >> i);
		if (mask & bit) {
			const char *attr_name = get_attr_name_by_index(g_L, schema_idx, i);
			if (attr_name) {
				int attr_size = 1;
				lua_rawgeti(g_L, schema_idx, i + 1);
				if (lua_istable(g_L, -1)) {
					lua_getfield(g_L, -1, "size");
					if (lua_isnumber(g_L, -1)) {
						attr_size = lua_tointeger(g_L, -1);
					}
					lua_pop(g_L, 1); // pop size
				}
				lua_pop(g_L, 1); // pop schema[i+1]

				// --- Callback ---
				lua_getfield(g_L, me_obj_idx, "_callbacks");
				if (lua_istable(g_L, -1)) {
					char cb_key[64];
					snprintf(cb_key, sizeof(cb_key), "get_%s", attr_name);
					lua_getfield(g_L, -1, cb_key);

					if (lua_isfunction(g_L, -1)) {
						lua_pushinteger(g_L, iid);
						// Call Lua function
						if (lua_pcall(g_L, 1, 1, 0) == 0) {
							if (lua_isnumber(g_L, -1)) {
								long long val = lua_tointeger(g_L, -1);
								int ssize = sizeof(attr_val) - (p - attr_val);
								if (attr_size == 1) snprintf(p, ssize, "%02X", (uint8_t)val);
								else if (attr_size == 2) snprintf(p, ssize, "%04X", (uint16_t)val);
								else if (attr_size == 4) snprintf(p, ssize, "%08X", (uint32_t)val);
								else snprintf(p, ssize, "%llX", val);
								p += attr_size*2;
							}
							else if (lua_isstring(g_L, -1)) {
								const char *str = lua_tostring(g_L, -1);
								int len = strlen(str);
								for (int j = 0; j < attr_size; j++) {
									if (j < len) {
										snprintf(attr_val + (j * 2), 3, "%02X", (unsigned char)str[j]);
									} else {
										snprintf(attr_val + (j * 2), 3, "00");
									}
								}
							}
							lua_pop(g_L, 1);
						} else {
							result = 9;
							lua_pop(g_L, 1);
						}
					}
					lua_pop(g_L, 1);
				}
				lua_settop(g_L, schema_idx);
			}
		}
	}

reply:
	blobmsg_add_u32(&b, "result", result);
	if (result == 0) {
		blobmsg_add_string(&b, "attr_data", attr_val);
	}
	ubus_send_reply(ctx, req, b.head);

	lua_settop(g_L, 0);
	return 0;
}


static const struct ubus_method omci_methods[] = {
	UBUS_METHOD_NOARG("list", omci_list_cb),
	UBUS_METHOD("info", omci_info_cb, info_policy),
	UBUS_METHOD("set", omci_set_cb, set_policy),
	UBUS_METHOD("get", omci_get_cb, get_policy),
};

static struct ubus_object_type omci_obj_type =
	UBUS_OBJECT_TYPE("omci.me_proxy", omci_methods);

static struct ubus_object omci_obj = {
	.name = "omci.me_proxy",
	.type = &omci_obj_type,
	.methods = omci_methods,
	.n_methods = ARRAY_SIZE(omci_methods),
};

void reload_plugins_handler(int sig) {
	printf("\n[Signal] SIGHUP received! Hot-reloading Lua plugins...\n");
	lua_State *old_L = g_L;

	g_L = NULL;
	if (old_L) {
		lua_close(old_L);
	}
	init_lua_env();
	if (load_lua_handler(PLUGIN_DIR) == 0) {
		printf("[System] All Lua plugins reloaded successfully.\n");
	} else {
		fprintf(stderr, "[Error] Failed to reload plugins.\n");
	}
}

int main() {
	init_lua_env();

	if (load_lua_handler(PLUGIN_DIR) == 0) {
		printf("[System] Load All Lua plugins\n");
	}

	uloop_init();
	signal(SIGHUP, reload_plugins_handler);
	g_ctx = ubus_connect(NULL);
	if (!g_ctx) {
		fprintf(stderr, "[Error] could not connect to ubusd\n");
		exit(-1);
	}
	ubus_add_uloop(g_ctx);

	if (ubus_add_object(g_ctx, &omci_obj) != 0) {
		fprintf(stderr, "[Error] could not register ubus object\n");
		exit(-1);
	}

	printf("[System] me_proxy start...\n");

	uloop_run();

	ubus_free(g_ctx);
	lua_close(g_L);
	uloop_done();

	exit(0);
}
