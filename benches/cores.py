import os,psutil,time,subprocess,socket,threading,http.server
class Web(http.server.BaseHTTPRequestHandler):
 def do_GET(self):
  self.send_response(200);self.end_headers();self.wfile.write(bytes(2**24))
 def log_message(self,*a):pass
server=http.server.HTTPServer(('127.0.0.1',32502),Web)
threading.Thread(target=server.serve_forever,daemon=True).start()
for binary,config,args in [('sing-box','{"log":{"disabled":true},"inbounds":[{"type":"socks","listen":"127.0.0.1","listen_port":32501}],"outbounds":[{"type":"direct"}]}',['run','-c','stdin']),('./xray','{"log":{"loglevel":"none"},"inbounds":[{"protocol":"socks","listen":"127.0.0.1","port":32501}],"outbounds":[{"protocol":"freedom"}]}',['run','-c','stdin:','-format','json'])]:
 t=time.monotonic();p=subprocess.Popen([binary]+args,stdin=-1);p.stdin.write(config.encode());p.stdin.close()
 try:
  for i in range(300):
   try:socket.create_connection(('127.0.0.1',32501),.2).close();break
   except:time.sleep(.005)
  else:raise Exception('timeout')
  start=time.monotonic()-t;proc=psutil.Process(p.pid);time.sleep(.4);proc.cpu_percent()
  print(binary,os.stat(proc.exe()).st_size,round(start*1000),round(proc.memory_info().rss/2**20,2),proc.cpu_percent(2))
  for i in range(3):
   subprocess.run(['curl','-fsS','--noproxy','','-x','socks5h://127.0.0.1:32501','http://127.0.0.1:32502','-o','/dev/null','-w','%{speed_download}\n'],check=True)
 finally:p.terminate();p.wait()
