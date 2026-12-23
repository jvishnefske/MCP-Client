# Provisioning a client

Release binaries carry no WiFi or server settings. Each device reads them at
boot from the `mcp` namespace of its NVS partition (offset `0x9000`, size
`0x6000` in `partitions_mcpsingle.csv`). Keys:

| Key | Type | Meaning |
| --- | --- | --- |
| `wifi_ssid` | string | WiFi network name (1-32 bytes) |
| `wifi_pass` | string | WiFi password (empty, 8-63 characters, or 64 hex digits) |
| `server_url` | string | MCP server, e.g. `https://mcp.example.org` (https only, optional `:port`) |
| `api_token` | string | this client's API token from the MCP server (32-128 characters of `A-Za-z0-9_-`) |
| `client_id` | u32 | this client's id in MCP |

A missing key falls back to `include/mcp_secrets.h` (local builds only), then
to the Kconfig defaults in `src/Kconfig.projbuild`.

```sh
cp mcp_nvs.csv.example mcp_nvs.csv        # git-ignored; fill in real values
python "$IDF_PATH/components/nvs_flash/nvs_partition_generator/nvs_partition_gen.py" \
  generate mcp_nvs.csv mcp_nvs.bin 0x6000
esptool.py --chip esp32 write_flash 0x9000 mcp_nvs.bin
shred -u mcp_nvs.csv mcp_nvs.bin
```

With PlatformIO the generator is in
`~/.platformio/packages/framework-espidf/components/nvs_flash/nvs_partition_generator/`.
Writing the app again does not touch NVS; `esptool.py erase_flash` does.
