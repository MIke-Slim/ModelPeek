'use strict';
const toast = (message) => { const el = document.querySelector('#toast'); el.textContent = message; el.style.display = 'block'; clearTimeout(toast.timer); toast.timer = setTimeout(() => { el.style.display = 'none'; }, 2800); };
document.querySelectorAll('[data-filter]').forEach(button => button.addEventListener('click', () => { const filter = button.dataset.filter; document.querySelectorAll('[data-filter]').forEach(b => { b.classList.toggle('active', b === button); b.setAttribute('aria-pressed', String(b === button)); }); document.querySelectorAll('[data-category]').forEach(card => { card.hidden = filter !== 'all' && card.dataset.category !== filter; }); }));
const donateDialog = document.querySelector('#donate-dialog');
document.querySelector('#donate-button').addEventListener('click', () => donateDialog.showModal());
document.querySelector('#close-donate').addEventListener('click', () => donateDialog.close());
donateDialog.addEventListener('click', event => { if (event.target === donateDialog) { const bounds = donateDialog.getBoundingClientRect(); if (event.clientX < bounds.left || event.clientX > bounds.right || event.clientY < bounds.top || event.clientY > bounds.bottom) donateDialog.close(); } });
const container = document.querySelector('#model-canvas');
const loading = document.querySelector('#model-loading');
const modelDefinitions = { gyro: { path: 'assets/models/spherical_gyroscope_ring.stl', name: '陀螺仪环架.stl', loader: 'stl' }, sink: { path: 'assets/models/heat_sink_extrusion.stl', name: '散热器.stl', loader: 'stl' }, drone: { path: 'assets/models/quadcopter_frame.obj', name: '四旋翼机架.obj', loader: 'obj' } };
let scene, camera, renderer, controls, currentModel, requestSerial = 0, showWireframe = false, animated = !matchMedia('(prefers-reduced-motion: reduce)').matches, sceneVisible = true;
function updateButton(id, active) { const button = document.querySelector(id); button.classList.toggle('active', active); button.setAttribute('aria-pressed', String(active)); }
function setMaterial(object) { object.traverse(child => { if (!child.isMesh) return; const old = child.material; if (Array.isArray(old)) old.forEach(m => m.dispose()); else if (old) old.dispose(); child.material = new THREE.MeshStandardMaterial({ color: 0xa2bde7, metalness: 0.42, roughness: 0.33, wireframe: showWireframe, side: THREE.DoubleSide }); }); }
function disposeModel(object) { object.traverse(child => { if (child.geometry) child.geometry.dispose(); if (Array.isArray(child.material)) child.material.forEach(m => m.dispose()); else if (child.material) child.material.dispose(); }); }
function fitModel() { camera.position.set(145, 105, 160); controls.target.set(0, 0, 0); controls.update(); }
async function loadModel(key) {
  const serial = ++requestSerial; const def = modelDefinitions[key]; loading.textContent = '正在加载示例模型…'; loading.style.display = 'flex';
  try {
    const loader = def.loader === 'stl' ? new THREE.STLLoader() : new THREE.OBJLoader();
    const data = await new Promise((resolve, reject) => loader.load(def.path, resolve, undefined, reject));
    const object = def.loader === 'stl' ? new THREE.Mesh(data, new THREE.MeshStandardMaterial()) : data;
    if (serial !== requestSerial) { disposeModel(object); return; }
    setMaterial(object); const box = new THREE.Box3().setFromObject(object); const size = box.getSize(new THREE.Vector3()); const center = box.getCenter(new THREE.Vector3()); const scale = 115 / Math.max(size.x, size.y, size.z, 0.001);
    const group = new THREE.Group(); object.position.sub(center); group.add(object); group.scale.setScalar(scale); group.rotation.x = -Math.PI / 2;
    if (currentModel) { scene.remove(currentModel); disposeModel(currentModel); } currentModel = group; scene.add(group); fitModel(); document.querySelector('#model-name').textContent = def.name; loading.style.display = 'none';
  } catch (error) { if (serial === requestSerial) { loading.textContent = '模型暂时无法加载，请刷新后重试。'; toast('演示加载失败，产品资料和下载仍可使用。'); } }
}
try {
  if (!window.THREE) throw new Error('3D library unavailable');
  scene = new THREE.Scene(); scene.background = new THREE.Color(0x101b2d);
  camera = new THREE.PerspectiveCamera(38, 1, 0.1, 1500);
  renderer = new THREE.WebGLRenderer({ antialias: true, alpha: false }); renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2)); renderer.outputEncoding = THREE.sRGBEncoding; renderer.toneMapping = THREE.ACESFilmicToneMapping; renderer.toneMappingExposure = 1.25; renderer.domElement.setAttribute('aria-label', '可拖动旋转的三维示例模型'); container.appendChild(renderer.domElement);
  controls = new THREE.OrbitControls(camera, renderer.domElement); controls.enableDamping = true; controls.dampingFactor = 0.075; controls.minDistance = 90; controls.maxDistance = 480; controls.enablePan = true; controls.autoRotate = animated; controls.autoRotateSpeed = 0.75;
  scene.add(new THREE.HemisphereLight(0xc7dfff, 0x344166, 1.35)); const mainLight = new THREE.DirectionalLight(0xffffff, 2.2); mainLight.position.set(100, 150, 100); scene.add(mainLight); const rim = new THREE.DirectionalLight(0x6198ff, 2.7); rim.position.set(-100, 70, -100); scene.add(rim); const soft = new THREE.DirectionalLight(0xffffff, 0.6); soft.position.set(0, -50, 120); scene.add(soft);
  const grid = new THREE.GridHelper(270, 24, 0x3b527c, 0x263950); grid.position.y = -65; grid.material.transparent = true; grid.material.opacity = 0.38; scene.add(grid);
  const resize = () => { const width = container.clientWidth, height = container.clientHeight; if (width < 1 || height < 1) return; camera.aspect = width / height; camera.updateProjectionMatrix(); renderer.setSize(width, height); };
  new ResizeObserver(resize).observe(container); resize(); fitModel();
  const observer = new IntersectionObserver(entries => { sceneVisible = entries[0].isIntersecting; }); observer.observe(container);
  function frame() { requestAnimationFrame(frame); if (document.hidden || !sceneVisible) return; controls.update(); renderer.render(scene, camera); } frame();
  document.querySelectorAll('[data-model]').forEach(button => button.addEventListener('click', () => { document.querySelectorAll('[data-model]').forEach(b => { b.classList.toggle('active', b === button); b.setAttribute('aria-pressed', String(b === button)); }); loadModel(button.dataset.model); }));
  document.querySelector('#rotate-button').addEventListener('click', () => { animated = !animated; controls.autoRotate = animated; updateButton('#rotate-button', animated); }); updateButton('#rotate-button', animated);
  document.querySelector('#wire-button').addEventListener('click', () => { showWireframe = !showWireframe; if (currentModel) currentModel.traverse(child => { if (child.isMesh) child.material.wireframe = showWireframe; }); updateButton('#wire-button', showWireframe); });
  document.querySelector('#view-button').addEventListener('click', () => { camera.position.set(0.01, 230, 0.01); controls.target.set(0, 0, 0); controls.autoRotate = false; animated = false; updateButton('#rotate-button', false); controls.update(); });
  document.querySelector('#reset-button').addEventListener('click', fitModel);
  controls.addEventListener('start', () => { controls.autoRotate = false; animated = false; updateButton('#rotate-button', false); });
  loadModel('gyro');
} catch (error) { loading.innerHTML = '<div style="padding:25px;text-align:center">当前浏览器无法显示 3D 演示。<br>请使用支持 WebGL 的浏览器。<br><a href="assets/explorer-demo.png" target="_blank" rel="noopener" style="display:inline-block;margin-top:12px;color:#9bc2ff">查看项目预览示意图 ↗</a></div>'; document.querySelectorAll('.preview-tools button').forEach(b => b.disabled = true); }
