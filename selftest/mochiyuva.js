import * as yuva from '../node_modules/src/index.js';

const ready = yuva.isNativeReady();
print(`MOCHIYUVA_NATIVE=${ready ? 'yes' : 'no'}`);

if (!ready) {
  print(`MOCHIYUVA_REASON=${yuva.nativeErrorText()}`);
}

const statusText = yuva.status();
print(`MOCHIYUVA_STATUS=${statusText}`);

if (ready) {
  print(`MOCHIYUVA_VERSION=${yuva.libuvVersion()}`);
  const loop = yuva.defaultLoop();
  print(`MOCHIYUVA_LOOP=${loop > 0 ? 'yes' : 'no'}`);
  print(`MOCHIYUVA_RUN=${yuva.run(loop, 2)}`);
  print(`MOCHIYUVA_LOOP_CLOSE=${yuva.loopClose(loop)}`);
}

print('ALL_OK');
