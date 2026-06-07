#include "include/web_server.h"
#include "include/gps_module.h"
#include "include/modbus_handler.h"
#include "include/mpu6050.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/sysinfo.h>
#include <unistd.h>

// Global variables from other modules
extern mpu6050_data_t current_mpu_data;
extern gps_data_t current_gps_data;
extern modbus_stats_t rs232_modbus_stats;
extern modbus_stats_t rs485_modbus_stats;

int web_server_init() {
  int listen_sock;
  struct sockaddr_in server_addr;
  if ((listen_sock = socket(AF_INET, SOCK_STREAM, 0)) < 0)
    return -1;
  int opt = 1;
  setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
  memset(&server_addr, 0, sizeof(server_addr));
  server_addr.sin_family = AF_INET;
  server_addr.sin_addr.s_addr = INADDR_ANY;
  server_addr.sin_port = htons(WEB_PORT);
  if (bind(listen_sock, (const struct sockaddr *)&server_addr,
           sizeof(server_addr)) < 0) {
    close(listen_sock);
    return -1;
  }
  if (listen(listen_sock, 10) < 0) {
    close(listen_sock);
    return -1;
  }
  int flags = fcntl(listen_sock, F_GETFL, 0);
  fcntl(listen_sock, F_SETFL, flags | O_NONBLOCK);
  printf("Web Server started on port %d\n", WEB_PORT);
  return listen_sock;
}

void get_system_status(char *buffer) {
  struct sysinfo si;
  sysinfo(&si);
  long total_ram = ((long)si.totalram * si.mem_unit) / 1024 / 1024;
  long free_ram = ((long)si.freeram * si.mem_unit) / 1024 / 1024;
  double loads[3];
  getloadavg(loads, 3);

  char ps_buf[2048] = "";
  // Try 'ps w' (no dash) which is common in some busybox/procps versions for
  // wide output
  FILE *fp = popen("ps w | head -n 15", "r");
  if (!fp)
    fp = popen("ps | head -n 15", "r"); // Fallback to standard ps

  if (fp) {
    char line[256];
    while (fgets(line, sizeof(line), fp)) {
      strncat(ps_buf, line, sizeof(ps_buf) - strlen(ps_buf) - 1);
    }
    pclose(fp);
  }

  if (strlen(ps_buf) == 0) {
    strcpy(ps_buf, "No processes found or 'ps' command failed.");
  }

  sprintf(buffer,
          "<h3>System Status</h3>"
          "<p>Uptime: %ld s | RAM: %ld/%ld MB | Load: %.2f</p>"
          "<h4>Process List (ps -w)</h4>"
          "<pre style='font-size:11px; background:#f4f4f4; padding:10px; "
          "overflow-x:auto;'>%s</pre>",
          si.uptime, (total_ram - free_ram), total_ram, loads[0], ps_buf);
}

void web_server_process(int server_sock) {
  struct sockaddr_in addr;
  socklen_t len = sizeof(addr);
  int client = accept(server_sock, (struct sockaddr *)&addr, &len);
  if (client < 0)
    return;

  char buf[2048];
  int r = read(client, buf, sizeof(buf) - 1);
  if (r <= 0) {
    close(client);
    return;
  }
  buf[r] = '\0';

  if (strstr(buf, "GET /api/data")) {
    struct sysinfo si;
    sysinfo(&si);
    double loads[3];
    getloadavg(loads, 3);
    long total = ((long)si.totalram * si.mem_unit) / 1024 / 1024;
    long used = total - (((long)si.freeram * si.mem_unit) / 1024 / 1024);

    char json[2048];
    snprintf(
        json, sizeof(json),
        "HTTP/1.1 200 OK\r\nContent-Type: "
        "application/json\r\nAccess-Control-Allow-Origin: *\r\n\r\n"
        "{\"mpu\":{\"r\":%.2f,\"p\":%.2f,\"raw\":\"%s\"},\"sys\":{\"load\":%."
        "2f,\"ram\":%ld},"
        "\"mb232\":{\"rx\":%u,\"tx\":%u,\"rx_raw\":\"%s\",\"tx_raw\":\"%s\"},"
        "\"mb485\":{\"rx\":%u,\"tx\":%u,\"rx_raw\":\"%s\",\"tx_raw\":\"%s\"},"
        "\"gps\":{\"fix\":%d,\"con\":%d,\"raw\":\"%s\"}}",
        current_mpu_data.roll, current_mpu_data.pitch,
        current_mpu_data.last_raw, loads[0], used,
        rs232_modbus_stats.rx_packets, rs232_modbus_stats.tx_packets,
        rs232_modbus_stats.last_rx_hex, rs232_modbus_stats.last_tx_hex,
        rs485_modbus_stats.rx_packets, rs485_modbus_stats.tx_packets,
        rs485_modbus_stats.last_rx_hex, rs485_modbus_stats.last_tx_hex,
        current_gps_data.valid, current_gps_data.connected,
        current_gps_data.last_raw);
    write(client, json, strlen(json));
    close(client);
    return;
  }

  // Send HTML in Chunks
  const char *h_head =
      "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n"
      "<html><head><title>Luckfox</title>"
      "<script src='https://cdn.jsdelivr.net/npm/chart.js'></script>"
      "<style>body{font-family:sans-serif;background:#eef2f5;padding:20px;}"
      ".card{background:white;padding:15px;margin:10px "
      "0;border-radius:10px;box-shadow:0 2px 5px rgba(0,0,0,0.1);}"
      ".grid{display:grid;grid-template-columns:1fr "
      "1fr;gap:15px;}canvas{max-height:200px;}</style></head><body>"
      "<h2>Luckfox Dashboard</h2>";
  write(client, h_head, strlen(h_head));

  const char *h_charts =
      "<div class='grid'><div class='card'>IMU Data<canvas "
      "id='c1'></canvas></div>"
      "<div class='card'>CPU Load<canvas id='c2'></canvas></div></div>";
  write(client, h_charts, strlen(h_charts));

  const char *h_refs =
      "<div class='grid'><div class='card'><b>RS232:</b> <span "
      "id='m2'>...</span><div style='font-size:10px;color:#666;'>TX: <span "
      "id='m2t'></span><br>RX: <span id='m2r'></span></div></div>"
      "<div class='card'><b>RS485:</b> <span id='m5'>...</span><div "
      "style='font-size:10px;color:#666;'>TX: <span id='m5t'></span><br>RX: "
      "<span id='m5r'></span></div></div></div>"
      "<div class='grid'><div class='card'><b>GPS:</b> <span "
      "id='gs'>...</span><div id='gsr' "
      "style='font-size:10px;color:#666;'></div></div>"
      "<div class='card'><b>MPU:</b> <span id='ms'>...</span><div id='msr' "
      "style='font-size:10px;color:#666;'></div></div></div>";
  write(client, h_refs, strlen(h_refs));

  const char *h_docs =
      "<div class='card'><h3>Peripheral Documentation</h3>"
      "<div class='grid'>"
      "<div><b>Modbus RTU (Slave 1):</b><br>Reg 0: Roll (x100)<br>Reg 1: Pitch "
      "(x100)<br>Reg 2: Temp (x100)</div>"
      "<div><b>Hardware Mapping:</b><br>RS232: UART3 (115200)<br>RS485: UART5 "
      "(9600)<br>GPS: NEO-6M (UART4) (9600)<br>IMU: I2C-3 (0x68)</div>"
      "</div></div>";
  write(client, h_docs, strlen(h_docs));

  char s[3072]; // Increased size for ps output
  get_system_status(s);
  char sc[4096];
  snprintf(sc, sizeof(sc), "<div class='card'>%s</div>", s);
  write(client, sc, strlen(sc));

  const char *js =
      "<script>console.log('OK');try{"
      "const cim=new "
      "Chart(document.getElementById('c1'),{type:'line',data:{labels:[],"
      "datasets:[{label:'Roll',data:[],borderColor:'blue'},{label:'Pitch',data:"
      "[],borderColor:'red'}]},options:{animation:false}});"
      "const cld=new "
      "Chart(document.getElementById('c2'),{type:'line',data:{labels:[],"
      "datasets:[{label:'Load',data:[],borderColor:'green'}]},options:{"
      "animation:false}});"
      "setInterval(()=>{fetch('/api/data').then(r=>r.json()).then(d=>{"
      "const n=new Date().toLocaleTimeString();"
      "document.getElementById('m2').innerText=`RX:${d.mb232.rx} "
      "TX:${d.mb232.tx}`;"
      "document.getElementById('m2t').innerText=d.mb232.tx_raw||'(No data)'; "
      "document.getElementById('m2r').innerText=d.mb232.rx_raw||'(No data)';"
      "document.getElementById('m5').innerText=`RX:${d.mb485.rx} "
      "TX:${d.mb485.tx}`;"
      "document.getElementById('m5t').innerText=d.mb485.tx_raw||'(No data)'; "
      "document.getElementById('m5r').innerText=d.mb485.rx_raw||'(No data)';"
      "const gsc=d.gps.con?'<span "
      "style=\"color:green\">Connected</span>':'<span "
      "style=\"color:red\">Disconnected</span>';"
      "document.getElementById('gs').innerHTML=`${gsc} | "
      "${d.gps.fix?'Fixed':'No Fix'}`;"
      "document.getElementById('gsr').innerText=d.gps.raw||'(No GPS data "
      "received yet)';"
      "document.getElementById('ms').innerText=`R:${d.mpu.r} P:${d.mpu.p}`; "
      "document.getElementById('msr').innerText=d.mpu.raw||'(No IMU data)';"
      "cim.data.labels.push(n); cim.data.datasets[0].data.push(d.mpu.r); "
      "cim.data.datasets[1].data.push(d.mpu.p);"
      "cld.data.labels.push(n); cld.data.datasets[0].data.push(d.sys.load);"
      "if(cim.data.labels.length>15){cim.data.labels.shift();cim.data.datasets["
      "0].data.shift();cim.data.datasets[1].data.shift();"
      "cld.data.labels.shift();cld.data.datasets[0].data.shift();}"
      "cim.update(); cld.update();})}, 1000);"
      "}catch(e){console.error(e);document.body.innerHTML+='<p>JS "
      "Error</p>';}</script></body></html>";
  write(client, js, strlen(js));
  close(client);
}
