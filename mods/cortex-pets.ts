const CORTEX_PETS_MOD = '0.1.0';
import net from 'node:net';

export default function cortexPets(cmd: any) {
  let sessionId = '';
  let lastModel = '';
  let socket: any = null;
  let connecting = false;
  let failedAt = 0;
  const queue: string[] = [];
  const maxQueue = 256;

  function socketPath(): string {
    const runtime = process.env.XDG_RUNTIME_DIR || ('/run/user/' + process.getuid());
    return runtime + '/cortex-pets/socket';
  }

  function detach(s: any) {
    if (socket === s) {
      socket = null;
      connecting = false;
    }
    try {
      s.destroy();
    } catch (e) {
    }
  }

  function fail(s: any) {
    failedAt = Date.now();
    detach(s);
  }

  function flush(s: any) {
    if (!s || s !== socket || s.connecting || s.destroyed) return;
    while (queue.length > 0) {
      const line = queue[0];
      try {
        s.write(line);
      } catch (e) {
        fail(s);
        return;
      }
      queue.shift();
    }
  }

  function ensureSocket() {
    if (socket) return;
    if (connecting) return;
    if (failedAt && Date.now() - failedAt < 5000) return;
    let s: any;
    try {
      s = new net.Socket();
      s.unref();
      socket = s;
      connecting = true;
      s.on('connect', () => {
        if (socket !== s) return;
        connecting = false;
        failedAt = 0;
        flush(s);
      });
      s.on('error', () => {
        fail(s);
      });
      s.on('close', () => {
        if (socket === s) {
          socket = null;
          connecting = false;
        }
      });
      s.connect(socketPath());
    } catch (e) {
      connecting = false;
      if (s) detach(s);
      failedAt = Date.now();
    }
  }

  function send(fields: any) {
    try {
      const message: any = {
        source: 'cmd',
        session: sessionId,
        pid: process.pid,
        cwd: process.cwd(),
      };
      for (const key of Object.keys(fields)) message[key] = fields[key];
      const line = JSON.stringify(message) + '\n';
      if (socket && !connecting && socket.writable && !socket.destroyed) {
        try {
          socket.write(line);
        } catch (e) {
          if (queue.length >= maxQueue) queue.shift();
          queue.push(line);
          fail(socket);
          return;
        }
      } else {
        if (queue.length >= maxQueue) queue.shift();
        queue.push(line);
      }
      ensureSocket();
    } catch (e) {
    }
  }

  cmd.on('run_start', (event: any) => {
    try {
      sessionId = String(event && event.sessionId ? event.sessionId : '');
      lastModel = '';
      send({ event: 'run_start' });
    } catch (e) {
    }
  });

  cmd.on('model_request_start', (event: any) => {
    try {
      const model = event && typeof event.model === 'string' ? event.model : '';
      if (!model || model === lastModel) return;
      lastModel = model;
      send({ event: 'model', model });
    } catch (e) {
    }
  });

  cmd.on('tool_queued', (event: any) => {
    try {
      const input = event && event.input && typeof event.input === 'object' ? event.input : {};
      const tool = typeof event.toolName === 'string' ? event.toolName : '';
      let file = '';
      if (typeof input.file_path === 'string' && input.file_path) file = input.file_path;
      else if (typeof input.path === 'string' && input.path) file = input.path;
      const note = typeof input.description === 'string' ? input.description : '';
      const fields: any = { event: 'tool', tool };
      if (file) fields.file = file;
      if (note) fields.note = note;
      send(fields);
    } catch (e) {
    }
  });

  cmd.on('subagent_start', (event: any) => {
    try {
      const helper = String(event && event.toolCallId ? event.toolCallId : '');
      if (!helper) return;
      send({ event: 'helper_start', helper });
    } catch (e) {
    }
  });

  cmd.on('subagent_progress', (event: any) => {
    try {
      const helper = String(event && event.toolCallId ? event.toolCallId : '');
      if (!helper) return;
      const tool = typeof event.toolName === 'string' ? event.toolName : '';
      send({ event: 'helper_tool', helper, tool });
    } catch (e) {
    }
  });

  cmd.on('subagent_stop', (event: any) => {
    try {
      const helper = String(event && event.toolCallId ? event.toolCallId : '');
      if (!helper) return;
      send({ event: 'helper_stop', helper });
    } catch (e) {
    }
  });

  cmd.on('run_end', (event: any) => {
    try {
      const result = event && event.result && typeof event.result === 'object' ? event.result : {};
      const reason = typeof result.stopReason === 'string' ? result.stopReason : '';
      const fields: any = { event: 'run_end', reason };
      if (typeof result.finalText === 'string') {
        fields.text = Array.from(result.finalText).slice(0, 600).join('');
      }
      send(fields);
    } catch (e) {
    }
  });

  cmd.on('session_shutdown', () => {
    try {
      send({ event: 'session_end' });
    } catch (e) {
    }
  });
}
