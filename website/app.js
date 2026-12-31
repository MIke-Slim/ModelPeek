'use strict';

// Toast helper
let toastTimer = null;
function showToast(message) {
  const el = document.getElementById('toast');
  if (!el) return;
  el.textContent = message;
  el.style.display = 'block';
  if (toastTimer) clearTimeout(toastTimer);
  toastTimer = setTimeout(() => {
    el.style.display = 'none';
    toastTimer = null;
  }, 2600);
}

// Copy-to-clipboard buttons (Winget command & SHA-256)
async function copyText(text) {
  try {
    if (navigator.clipboard && window.isSecureContext) {
      await navigator.clipboard.writeText(text);
      return true;
    }
  } catch (_) {}
  try {
    const ta = document.createElement('textarea');
    ta.value = text;
    ta.setAttribute('readonly', '');
    ta.style.position = 'fixed';
    ta.style.opacity = '0';
    document.body.appendChild(ta);
    ta.select();
    const ok = document.execCommand('copy');
    document.body.removeChild(ta);
    return ok;
  } catch (_) {
    return false;
  }
}

document.querySelectorAll('[data-copy]').forEach((btn) => {
  btn.addEventListener('click', async () => {
    const val = btn.getAttribute('data-copy') || '';
    const ok = await copyText(val);
    showToast(ok ? '已复制到剪贴板' : '复制失败，请手动选中复制');
  });
});

// Format category filter
document.querySelectorAll('[data-filter]').forEach((button) => {
  button.addEventListener('click', () => {
    const filter = button.dataset.filter;
    document.querySelectorAll('[data-filter]').forEach((b) => {
      const active = b === button;
      b.classList.toggle('active', active);
      b.setAttribute('aria-pressed', String(active));
    });
    document.querySelectorAll('[data-category]').forEach((card) => {
      card.hidden = filter !== 'all' && card.dataset.category !== filter;
    });
  });
});

// Alipay QR dialog
const donateDialog = document.getElementById('donate-dialog');
const openDonate = () => {
  if (donateDialog && typeof donateDialog.showModal === 'function') {
    donateDialog.showModal();
  }
};
const donateBtn = document.getElementById('donate-button');
const donateQr = document.getElementById('donate-qr-trigger');
const closeDonate = document.getElementById('close-donate');

if (donateBtn) donateBtn.addEventListener('click', openDonate);
if (donateQr) donateQr.addEventListener('click', openDonate);
if (closeDonate) closeDonate.addEventListener('click', () => donateDialog.close());
if (donateDialog) {
  donateDialog.addEventListener('click', (event) => {
    if (event.target === donateDialog) {
      const bounds = donateDialog.getBoundingClientRect();
      if (
        event.clientX < bounds.left ||
        event.clientX > bounds.right ||
        event.clientY < bounds.top ||
        event.clientY > bounds.bottom
      ) {
        donateDialog.close();
      }
    }
  });
}

// Live Three.js 3D Preview Simulator
const container = document.getElementById('model-canvas');
const loading = document.getElementById('model-loading');
const modelNameEl = document.getElementById('model-name');
const statVertsEl = document.getElementById('stat-verts');
const statFacesEl = document.getElementById('stat-faces');

const modelDefinitions = {
  gyro: {
    path: 'assets/models/spherical_gyroscope_ring.stl',
    name: '陀螺仪环架.stl',
    loader: 'stl',
    color: 0x93c5fd
  },
  sink: {
    path: 'assets/models/heat_sink_extrusion.stl',
    name: '挤出散热器.stl',
    loader: 'stl',
    color: 0x67e8f9
  },
  drone: {
    path: 'assets/models/quadcopter_frame.obj',
    name: '四旋翼机架.obj',
    loader: 'obj',
    color: 0xc4b5fd
  }
};

let scene, camera, renderer, controls;
let currentModel = null;
let edgeGroup = null;
let requestSerial = 0;
let renderMode = 'shaded_edges';
let autoRotate = !window.matchMedia('(prefers-reduced-motion: reduce)').matches;
let sceneVisible = true;

function setBtnActive(el, active) {
  if (!el) return;
  el.classList.toggle('active', active);
  el.setAttribute('aria-pressed', String(active));
}

function disposeObject(object) {
  if (!object) return;
  object.traverse((child) => {
    if (child.geometry) child.geometry.dispose();
    if (Array.isArray(child.material)) {
      child.material.forEach((m) => m && m.dispose());
    } else if (child.material) {
      child.material.dispose();
    }
  });
}

function applyMaterialAndStats(object, colorHex) {
  let verts = 0;
  let faces = 0;
  object.traverse((child) => {
    if (!child.isMesh) return;
    if (Array.isArray(child.material)) {
      child.material.forEach((m) => m && m.dispose());
    } else if (child.material) {
      child.material.dispose();
    }
    child.material = new THREE.MeshStandardMaterial({
      color: colorHex,
      metalness: 0.48,
      roughness: 0.28,
      wireframe: renderMode === 'wireframe',
      side: THREE.DoubleSide
    });
    if (child.geometry && child.geometry.attributes && child.geometry.attributes.position) {
      const vc = child.geometry.attributes.position.count;
      verts += vc;
      faces += child.geometry.index ? child.geometry.index.count / 3 : vc / 3;
    }
  });
  return { verts: Math.round(verts), faces: Math.round(faces) };
}

function rebuildEdges(model) {
  if (edgeGroup) {
    scene.remove(edgeGroup);
    disposeObject(edgeGroup);
    edgeGroup = null;
  }
  if (!model || renderMode !== 'shaded_edges') return;

  model.updateMatrixWorld(true);
  const group = new THREE.Group();
  let totalFaces = 0;
  model.traverse((child) => {
    if (!child.isMesh || !child.geometry) return;
    const fc = child.geometry.index
      ? child.geometry.index.count / 3
      : (child.geometry.attributes.position ? child.geometry.attributes.position.count / 3 : 0);
    if (fc > 22000 || totalFaces + fc > 42000) return;
    totalFaces += fc;

    const edges = new THREE.EdgesGeometry(child.geometry, 26);
    const lineMat = new THREE.LineBasicMaterial({
      color: 0x0f172a,
      transparent: true,
      opacity: 0.65
    });
    const lines = new THREE.LineSegments(edges, lineMat);
    lines.matrix = child.matrixWorld.clone();
    lines.matrixAutoUpdate = false;
    group.add(lines);
  });
  edgeGroup = group;
  scene.add(edgeGroup);
}

function setRenderMode(mode) {
  renderMode = mode;
  document.querySelectorAll('[data-render]').forEach((btn) => {
    setBtnActive(btn, btn.dataset.render === mode);
  });
  if (!currentModel) return;
  currentModel.traverse((child) => {
    if (child.isMesh && child.material) {
      const mats = Array.isArray(child.material) ? child.material : [child.material];
      mats.forEach((m) => {
        if (m) m.wireframe = mode === 'wireframe';
      });
    }
  });
  rebuildEdges(currentModel);
}

function setCameraView(type) {
  if (!camera || !controls) return;
  if (type === 'top') {
    camera.position.set(0.01, 225, 0.01);
  } else if (type === 'front') {
    camera.position.set(0, 12, 225);
  } else {
    camera.position.set(145, 102, 162);
  }
  controls.target.set(0, 0, 0);
  controls.update();
}

function stopAutoRotate() {
  if (!autoRotate) return;
  autoRotate = false;
  if (controls) controls.autoRotate = false;
  setBtnActive(document.getElementById('rotate-button'), false);
}

function setLoadingText(text, showSpinner) {
  if (!loading) return;
  loading.textContent = '';
  if (showSpinner) {
    const sp = document.createElement('span');
    sp.className = 'spinner';
    sp.setAttribute('aria-hidden', 'true');
    loading.appendChild(sp);
  }
  const msg = document.createElement('span');
  msg.textContent = text;
  loading.appendChild(msg);
  loading.style.display = 'flex';
}

async function loadModel(key) {
  const serial = ++requestSerial;
  const def = modelDefinitions[key];
  if (!def) return;

  setLoadingText('正在加载示例模型…', true);
  try {
    const loader = def.loader === 'stl' ? new THREE.STLLoader() : new THREE.OBJLoader();
    const data = await new Promise((resolve, reject) => loader.load(def.path, resolve, undefined, reject));
    const object = def.loader === 'stl' ? new THREE.Mesh(data, new THREE.MeshStandardMaterial()) : data;

    if (serial !== requestSerial) {
      disposeObject(object);
      return;
    }

    const stats = applyMaterialAndStats(object, def.color);
    const box = new THREE.Box3().setFromObject(object);
    const size = box.getSize(new THREE.Vector3());
    const center = box.getCenter(new THREE.Vector3());
    const scale = 116 / Math.max(size.x, size.y, size.z, 0.001);

    const group = new THREE.Group();
    object.position.sub(center);
    group.add(object);
    group.scale.setScalar(scale);
    group.rotation.x = -Math.PI / 2;

    if (currentModel) {
      scene.remove(currentModel);
      disposeObject(currentModel);
    }
    currentModel = group;
    scene.add(group);
    rebuildEdges(currentModel);
    setCameraView('iso');

    if (modelNameEl) modelNameEl.textContent = def.name;
    if (statVertsEl) statVertsEl.textContent = stats.verts.toLocaleString();
    if (statFacesEl) statFacesEl.textContent = stats.faces.toLocaleString();
    if (loading) loading.style.display = 'none';
  } catch (_) {
    if (serial === requestSerial) {
      setLoadingText('模型暂时无法加载，请刷新重试。', false);
      showToast('示例模型加载失败，不影响下载使用。');
    }
  }
}

try {
  if (!window.THREE) throw new Error('Three.js unavailable');

  scene = new THREE.Scene();
  camera = new THREE.PerspectiveCamera(36, 1, 0.1, 1600);
  renderer = new THREE.WebGLRenderer({ antialias: true, alpha: true });
  renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));
  renderer.outputEncoding = THREE.sRGBEncoding;
  renderer.toneMapping = THREE.ACESFilmicToneMapping;
  renderer.toneMappingExposure = 1.25;
  renderer.domElement.setAttribute('aria-label', '可拖动旋转的三维示例模型');
  container.appendChild(renderer.domElement);

  controls = new THREE.OrbitControls(camera, renderer.domElement);
  controls.enableDamping = true;
  controls.dampingFactor = 0.075;
  controls.minDistance = 85;
  controls.maxDistance = 480;
  controls.enablePan = true;
  controls.autoRotate = autoRotate;
  controls.autoRotateSpeed = 0.85;

  // Studio lighting
  scene.add(new THREE.HemisphereLight(0xdbeafe, 0x1e293b, 1.35));
  const keyLight = new THREE.DirectionalLight(0xffffff, 2.2);
  keyLight.position.set(120, 160, 120);
  scene.add(keyLight);
  const rimLight = new THREE.DirectionalLight(0x38bdf8, 2.5);
  rimLight.position.set(-120, 80, -110);
  scene.add(rimLight);
  const fillLight = new THREE.DirectionalLight(0x818cf8, 0.7);
  fillLight.position.set(0, -60, 130);
  scene.add(fillLight);

  const grid = new THREE.GridHelper(280, 24, 0x3b82f6, 0x1e293b);
  grid.position.y = -62;
  grid.material.transparent = true;
  grid.material.opacity = 0.35;
  scene.add(grid);

  const handleResize = () => {
    const w = container.clientWidth;
    const h = container.clientHeight;
    if (w < 1 || h < 1) return;
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
    renderer.setSize(w, h);
  };
  new ResizeObserver(handleResize).observe(container);
  handleResize();
  setCameraView('iso');

  const io = new IntersectionObserver((entries) => {
    sceneVisible = entries[0].isIntersecting;
  });
  io.observe(container);

  const renderLoop = () => {
    requestAnimationFrame(renderLoop);
    if (document.hidden || !sceneVisible) return;
    controls.update();
    renderer.render(scene, camera);
  };
  renderLoop();

  // Wire model picker buttons
  document.querySelectorAll('[data-model]').forEach((btn) => {
    btn.addEventListener('click', () => {
      document.querySelectorAll('[data-model]').forEach((b) => setBtnActive(b, b === btn));
      loadModel(btn.dataset.model);
    });
  });

  // Wire render mode buttons
  document.querySelectorAll('[data-render]').forEach((btn) => {
    btn.addEventListener('click', () => setRenderMode(btn.dataset.render));
  });

  // Wire view buttons
  const viewTop = document.getElementById('view-top');
  const viewFront = document.getElementById('view-front');
  const viewIso = document.getElementById('view-iso');
  const resetBtn = document.getElementById('reset-button');
  const rotateBtn = document.getElementById('rotate-button');

  if (viewTop) viewTop.addEventListener('click', () => { stopAutoRotate(); setCameraView('top'); });
  if (viewFront) viewFront.addEventListener('click', () => { stopAutoRotate(); setCameraView('front'); });
  if (viewIso) viewIso.addEventListener('click', () => setCameraView('iso'));
  if (resetBtn) resetBtn.addEventListener('click', () => setCameraView('iso'));
  if (rotateBtn) {
    setBtnActive(rotateBtn, autoRotate);
    rotateBtn.addEventListener('click', () => {
      autoRotate = !autoRotate;
      controls.autoRotate = autoRotate;
      setBtnActive(rotateBtn, autoRotate);
    });
  }

  controls.addEventListener('start', stopAutoRotate);
  loadModel('gyro');
} catch (_) {
  setLoadingText('当前浏览器暂不支持 WebGL，可查看下方功能截图。', false);
  document.querySelectorAll('.vp-btn').forEach((b) => { b.disabled = true; });
}
