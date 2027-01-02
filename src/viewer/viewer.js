/**
 * ModelPeek 3D Previewer Engine
 * High-performance, lightweight WebGL viewer for CAD & 3D models.
 */

const I18N = {
    zh: {
        mode_shaded_edges: "渲染+边线",
        mode_shaded: "纯实体",
        mode_wireframe: "线框",
        view_iso: "等轴测",
        view_top: "顶视",
        view_front: "前视",
        view_right: "右视",
        fit: "适配",
        dimensions: "📐 标注",
        measure: "📏 测量",
        section: "✂️ 剖切",
        tree: "🌲 部件",
        theme_dark: "🌌 深色科技",
        theme_blueprint: "📐 工业蓝图",
        theme_studio: "💡 摄影白底",
        theme_grid: "🏁 透明棋盘",
        dims_label: "外形尺寸:",
        verts_label: "顶点数量:",
        faces_label: "三角面数:",
        measure_title: "📏 测距:",
        measure_prompt: "点击模型拾取两点",
        measure_clear: "清除",
        measure_close: "关闭",
        section_title: "✂️ 剖切:",
        section_invert: "反向",
        section_close: "关闭",
        tree_title: "🌲 零部件结构树",
        tree_all: "👁️ 显示全部",
        tree_close: "✕",
        tree_search_placeholder: "🔍 搜索零部件名称...",
        tree_status: "点击部件选中高亮，点眼睛切换可见性",
        loading: "正在解析模型...",
        waiting: "等待选择模型...",
        mode_2d: "📐 2D 平面",
        fit_2d: "适配全图",
        rotate_2d: "↻ 旋转90°",
        tree_2d: "🗂️ 图层",
        tree_title_2d: "🗂️ 图纸图层",
        dims_label_2d: "图纸尺寸:",
        hint_2d: "左键/中键/右键拖动平移 · 滚轮缩放 · 双击适配全图",
        hint_3d: "左键旋转 · 中键/右键平移 · 滚轮缩放 · 双击适配",
        toast_mode_2d: "已切换至 2D 平面图纸模式",
        toast_mode_3d: "已切换至 3D 立体视图模式",
        toast_dim_on: "已开启包围盒尺寸标注",
        toast_dim_off: "已关闭包围盒尺寸标注"
    },
    en: {
        mode_shaded_edges: "Shaded+Edges",
        mode_shaded: "Shaded",
        mode_wireframe: "Wireframe",
        view_iso: "Isometric",
        view_top: "Top",
        view_front: "Front",
        view_right: "Right",
        fit: "Fit",
        dimensions: "📐 BBox",
        measure: "📏 Measure",
        section: "✂️ Section",
        tree: "🌲 Parts",
        theme_dark: "🌌 Dark Tech",
        theme_blueprint: "📐 Blueprint",
        theme_studio: "💡 Studio White",
        theme_grid: "🏁 Transparent",
        dims_label: "Dimensions:",
        verts_label: "Vertices:",
        faces_label: "Triangles:",
        measure_title: "📏 Measure:",
        measure_prompt: "Click 2 points on model",
        measure_clear: "Clear",
        measure_close: "Close",
        section_title: "✂️ Section:",
        section_invert: "Invert",
        section_close: "Close",
        tree_title: "🌲 Assembly Tree",
        tree_all: "👁️ Show All",
        tree_close: "✕",
        tree_search_placeholder: "🔍 Search parts...",
        tree_status: "Click to select & highlight, eye to toggle visibility",
        loading: "Loading 3D model...",
        waiting: "Select a 3D model to view...",
        mode_2d: "📐 2D Plan",
        fit_2d: "Fit Sheet",
        rotate_2d: "↻ 90°",
        tree_2d: "🗂️ Layers",
        tree_title_2d: "🗂️ Drawing Layers",
        dims_label_2d: "Sheet Size:",
        hint_2d: "Drag (L/M/R) Pan · Wheel Zoom · Dbl-Click Fit",
        hint_3d: "L-Drag Rotate · M/R-Drag Pan · Wheel Zoom · Dbl-Click Fit",
        toast_mode_2d: "Switched to 2D planar drawing mode",
        toast_mode_3d: "Switched to 3D perspective view",
        toast_dim_on: "Bounding box dimensions enabled",
        toast_dim_off: "Bounding box dimensions disabled"
    }
};

class ModelPeekViewer {
    constructor(containerId) {
        this.container = document.getElementById(containerId);
        this.scene = null;
        this.camera = null;
        this.perspectiveCamera = null;
        this.orthoCamera = null;
        this.is2DMode = false;
        this.currentExt = '';
        this.orthoBaseHeight = 200;
        this.drawingRotationDeg = 0;
        this.renderer = null;
        this.controls = null;
        this.currentModel = null;
        this.edgeLines = null;
        this.loadGeneration = 0;
        this._loadedScripts = {};
        this._needsRender = true;
        this._rafId = null;
        this._idleFrames = 0;
        this._lastCamPos = new THREE.Vector3();
        this._lastTarget = new THREE.Vector3();
        this._edgeTimer = null;
        this.gridHelper = null;
        this.axesHelper = null;
        this.renderMode = 'shaded_edges'; // 'shaded', 'shaded_edges', 'wireframe'
        this.modelBBox = null;
        this.modelCenter = new THREE.Vector3();
        this.modelRadius = 100;

        // Measurement & Section Tools
        this.isMeasuring = false;
        this.measurePoints = [];
        this.measureMarkers = [];
        this.measureLine = null;
        this.raycaster = new THREE.Raycaster();
        this.mouse = new THREE.Vector2();

        this.isSectioning = false;
        this.sectionAxis = 'x';
        this.sectionInvert = false;
        this.sectionSliderVal = 50;
        this.clipPlane = new THREE.Plane(new THREE.Vector3(1, 0, 0), 0);

        // Assembly Model Tree & Themes
        this.modelComponents = [];
        this.selectedComponentId = null;
        this.highlightHelper = null;
        this.treeSearchFilter = '';
        this.currentTheme = 'theme-dark';
        this.ambientLight = null;

        // Bounding Box 3D Dimensions & Localization
        this.showDimensions = false;
        this.dimensionGroup = null;
        this.lang = 'zh';

        this.init();
        this.initPreferences();
        this.setupEventListeners();
        this.checkUrlParameters();
    }

    init() {
        const width = this.container.clientWidth || window.innerWidth;
        const height = this.container.clientHeight || window.innerHeight;

        // 1. Scene
        this.scene = new THREE.Scene();
        this.scene.background = null; // transparent to allow CSS radial gradient

        // 2. Dual Cameras (Perspective for 3D, Orthographic for 2D planar drawings)
        const aspect = width / Math.max(height, 1);
        this.perspectiveCamera = new THREE.PerspectiveCamera(45, aspect, 0.1, 10000);
        this.perspectiveCamera.position.set(150, 150, 200);
        this.orthoCamera = new THREE.OrthographicCamera(
            -100 * aspect, 100 * aspect, 100, -100, 0.1, 10000
        );
        this.orthoCamera.position.set(0, 0, 500);
        this.camera = this.perspectiveCamera;

        // 3. Renderer (avoid preserveDrawingBuffer & logarithmicDepthBuffer for crisp GPU perf)
        this.renderer = new THREE.WebGLRenderer({
            antialias: true,
            alpha: true,
            powerPreference: "high-performance"
        });
        this.renderer.setSize(width, height);
        this.renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 1.5));
        this.renderer.toneMapping = THREE.ACESFilmicToneMapping;
        this.renderer.toneMappingExposure = 1.1;
        this.renderer.localClippingEnabled = true;
        this.container.appendChild(this.renderer.domElement);

        this.renderer.domElement.addEventListener('webglcontextlost', (e) => {
            e.preventDefault();
            if (this._rafId !== null) {
                cancelAnimationFrame(this._rafId);
                this._rafId = null;
            }
        }, false);
        this.renderer.domElement.addEventListener('webglcontextrestored', () => {
            this.requestRender();
        }, false);

        // 4. OrbitControls (middle & right button pan by default, like AutoCAD/SolidWorks)
        this.controls = new THREE.OrbitControls(this.camera, this.renderer.domElement);
        this.controls.enableDamping = true;
        this.controls.dampingFactor = 0.08;
        this.controls.screenSpacePanning = true;
        this.controls.zoomSpeed = 1.2;
        this.controls.maxDistance = 10000;
        this.controls.minDistance = 0.1;
        this.controls.mouseButtons.LEFT = THREE.MOUSE.ROTATE;
        this.controls.mouseButtons.MIDDLE = THREE.MOUSE.PAN;
        this.controls.mouseButtons.RIGHT = THREE.MOUSE.PAN;
        this.controls.addEventListener('change', () => this.requestRender());
        this.renderer.domElement.addEventListener('dblclick', () => this.fitView());

        // 5. Lighting Setup (Professional CAD Studio Lights)
        const ambientLight = new THREE.AmbientLight(0xffffff, 0.65);
        this.ambientLight = ambientLight;
        this.scene.add(ambientLight);

        const keyLight = new THREE.DirectionalLight(0xffffff, 0.75);
        keyLight.position.set(1, 1.5, 1).normalize();
        this.scene.add(keyLight);

        const fillLight = new THREE.DirectionalLight(0xd8e2ec, 0.45);
        fillLight.position.set(-1, 0.8, -1).normalize();
        this.scene.add(fillLight);

        const backLight = new THREE.DirectionalLight(0x88c0d0, 0.35);
        backLight.position.set(0, -1, 0).normalize();
        this.scene.add(backLight);

        // 6. Helpers
        this.createEnvironmentHelpers(200);

        // 7. On-Demand Render Loop (0% CPU/GPU when idle)
        this.requestRender();

        window.addEventListener('resize', () => this.onWindowResize());
    }

    requestRender() {
        this._needsRender = true;
        this._idleFrames = 0;
        if (this._rafId === null) {
            this._rafId = requestAnimationFrame(() => this._renderLoop());
        }
    }

    _renderLoop() {
        this._rafId = null;
        if (!this.renderer || !this.scene || !this.camera) return;

        const changed = this.controls ? this.controls.update() : false;
        const posMoved = this.camera.position.distanceToSquared(this._lastCamPos) > 1e-10;
        const tgtMoved = this.controls ? (this.controls.target.distanceToSquared(this._lastTarget) > 1e-10) : false;

        if (this._needsRender || changed || posMoved || tgtMoved) {
            this.renderer.render(this.scene, this.camera);
            this._needsRender = false;
            this._lastCamPos.copy(this.camera.position);
            if (this.controls) this._lastTarget.copy(this.controls.target);
            this._idleFrames = (changed || posMoved || tgtMoved) ? 0 : (this._idleFrames + 1);
        } else {
            this._idleFrames++;
        }

        if (this._idleFrames < 2) {
            this._rafId = requestAnimationFrame(() => this._renderLoop());
        }
    }

    loadScript(src) {
        if (this._loadedScripts[src]) return this._loadedScripts[src];
        const promise = new Promise((resolve, reject) => {
            const s = document.createElement('script');
            s.src = src;
            s.async = true;
            s.onload = () => resolve();
            s.onerror = () => {
                delete this._loadedScripts[src];
                reject(new Error(`Failed to load script: ${src}`));
            };
            document.head.appendChild(s);
        });
        this._loadedScripts[src] = promise;
        return promise;
    }

    async ensureLoaderForExt(ext) {
        const loaderMap = {
            stl: [],
            obj: ['libs/OBJLoader.js'],
            glb: ['libs/GLTFLoader.js'],
            gltf: ['libs/GLTFLoader.js'],
            '3mf': ['libs/fflate.min.js', 'libs/3MFLoader.js?v=2'],
            fbx: ['libs/fflate.min.js', 'libs/NURBSUtils.js', 'libs/NURBSCurve.js', 'libs/FBXLoader.js'],
            ply: ['libs/PLYLoader.js'],
            gcode: ['libs/GCodeLoader.js'],
            dae: ['libs/ColladaLoader.js'],
            '3ds': ['libs/TDSLoader.js'],
            dxf: ['libs/DXFLoader.js?v=2'],
            pcd: ['libs/PCDLoader.js']
        };
        const scripts = loaderMap[ext];
        if (!scripts) return false;
        for (const src of scripts) {
            await this.loadScript(src);
        }
        return true;
    }

    disposeHierarchy(node) {
        if (!node) return;
        node.traverse((child) => {
            if (child.geometry) {
                child.geometry.dispose();
            }
            if (child.material) {
                const mats = Array.isArray(child.material) ? child.material : [child.material];
                mats.forEach((mat) => {
                    if (!mat) return;
                    if (mat.map) mat.map.dispose();
                    if (mat.normalMap) mat.normalMap.dispose();
                    if (mat.roughnessMap) mat.roughnessMap.dispose();
                    if (mat.metalnessMap) mat.metalnessMap.dispose();
                    if (mat.emissiveMap) mat.emissiveMap.dispose();
                    mat.dispose();
                });
            }
        });
    }

    createEnvironmentHelpers(size) {
        if (this.gridHelper) {
            this.scene.remove(this.gridHelper);
            this.disposeHierarchy(this.gridHelper);
            this.gridHelper = null;
        }
        if (this.axesHelper) {
            this.scene.remove(this.axesHelper);
            this.disposeHierarchy(this.axesHelper);
            this.axesHelper = null;
        }

        // Subtle CAD Ground Grid
        this.gridHelper = new THREE.GridHelper(size * 2, 20, 0x4c566a, 0x3b4252);
        this.gridHelper.position.y = 0;
        this.scene.add(this.gridHelper);

        // RGB Coordinate axes helper
        this.axesHelper = new THREE.AxesHelper(size * 0.4);
        this.axesHelper.renderOrder = 1;
        this.scene.add(this.axesHelper);
    }

    updateOrthoFrustum(width, height) {
        if (!this.orthoCamera) return;
        const aspect = width / Math.max(height, 1);
        const halfH = Math.max(this.orthoBaseHeight || 200, 1) * 0.5;
        const halfW = halfH * aspect;
        this.orthoCamera.left = -halfW;
        this.orthoCamera.right = halfW;
        this.orthoCamera.top = halfH;
        this.orthoCamera.bottom = -halfH;
        this.orthoCamera.updateProjectionMatrix();
    }

    updateModeLabels() {
        const t = I18N[this.lang || 'zh'];
        const hintEl = document.getElementById('hud-hint');
        if (hintEl) {
            hintEl.innerText = this.is2DMode ? t.hint_2d : t.hint_3d;
        }
        const treeBtnLbl = document.getElementById('tree-btn-label');
        if (treeBtnLbl) {
            treeBtnLbl.innerText = this.is2DMode ? t.tree_2d : t.tree;
        }
        const treeTitle = document.querySelector('.tree-title');
        if (treeTitle) {
            treeTitle.innerText = this.is2DMode ? t.tree_title_2d : t.tree_title;
        }
        const statLabels = document.querySelectorAll('#info-panel .stat-label');
        if (statLabels.length >= 1) {
            statLabels[0].innerText = this.is2DMode ? t.dims_label_2d : t.dims_label;
        }
        const back2DBtn = document.getElementById('btn-back-to-2d');
        if (back2DBtn) {
            back2DBtn.classList.toggle('hidden', this.is2DMode || this.currentExt !== 'dxf');
        }
    }

    setViewMode2D(enable, skipFit = false) {
        this.is2DMode = !!enable;
        document.body.classList.toggle('mode-2d', this.is2DMode);

        this.camera = this.is2DMode ? this.orthoCamera : this.perspectiveCamera;
        if (this.controls) {
            this.controls.object = this.camera;
            if (this.is2DMode) {
                this.controls.enableRotate = false;
                this.controls.enablePan = true;
                this.controls.screenSpacePanning = true;
                this.controls.mouseButtons.LEFT = THREE.MOUSE.PAN;
                this.controls.mouseButtons.MIDDLE = THREE.MOUSE.PAN;
                this.controls.mouseButtons.RIGHT = THREE.MOUSE.PAN;
                this.controls.touches.ONE = THREE.TOUCH.PAN;
                this.controls.touches.TWO = THREE.TOUCH.DOLLY_PAN;
                this.controls.minZoom = 0.05;
                this.controls.maxZoom = 200;
                if (this.isSectioning) this.toggleSection(false);
            } else {
                this.controls.enableRotate = true;
                this.controls.enablePan = true;
                this.controls.screenSpacePanning = true;
                this.controls.mouseButtons.LEFT = THREE.MOUSE.ROTATE;
                this.controls.mouseButtons.MIDDLE = THREE.MOUSE.PAN;
                this.controls.mouseButtons.RIGHT = THREE.MOUSE.PAN;
                this.controls.touches.ONE = THREE.TOUCH.ROTATE;
                this.controls.touches.TWO = THREE.TOUCH.DOLLY_PAN;
            }
        }

        if (this.gridHelper) this.gridHelper.visible = !this.is2DMode;
        if (this.axesHelper) this.axesHelper.visible = !this.is2DMode;

        this.updateModeLabels();
        if (!skipFit) this.fitView();
        this.requestRender();
    }

    rotate2D(deltaDeg) {
        if (!this.currentModel || !this.is2DMode) return;
        this.drawingRotationDeg = (this.drawingRotationDeg + deltaDeg) % 360;
        this.currentModel.rotation.z -= (deltaDeg * Math.PI) / 180;
        this.currentModel.updateMatrixWorld(true);
        const bbox = new THREE.Box3().setFromObject(this.currentModel);
        this.modelBBox = bbox;
        const size = new THREE.Vector3();
        bbox.getSize(size);
        bbox.getCenter(this.modelCenter);
        this.modelRadius = Math.max(size.x, size.y, size.z) || 100;
        if (this.showDimensions) this.buildDimensionAnnotations();
        this.fitView();
        this.requestRender();
    }

    applyDxfThemeColors() {
        if (!this.currentModel) return;
        const isLight = (this.currentTheme === 'theme-studio');
        this.currentModel.traverse((child) => {
            if (child.userData && child.userData.isDxfLines && child.userData.origColors && child.geometry && child.geometry.attributes.color) {
                const orig = child.userData.origColors;
                const attr = child.geometry.attributes.color;
                const arr = attr.array;
                for (let i = 0; i < orig.length; i += 3) {
                    const r = orig[i], g = orig[i + 1], b = orig[i + 2];
                    if (isLight) {
                        const lum = 0.299 * r + 0.587 * g + 0.114 * b;
                        if (lum > 0.72 && Math.abs(r - b) < 0.25) {
                            arr[i] = 0.10; arr[i + 1] = 0.14; arr[i + 2] = 0.22;
                        } else if (r > 0.8 && g > 0.7 && b < 0.3) {
                            arr[i] = 0.68; arr[i + 1] = 0.42; arr[i + 2] = 0.0;
                        } else {
                            arr[i] = r * 0.72; arr[i + 1] = g * 0.72; arr[i + 2] = b * 0.72;
                        }
                    } else {
                        arr[i] = r; arr[i + 1] = g; arr[i + 2] = b;
                    }
                }
                attr.needsUpdate = true;
            } else if (child.userData && child.userData.isTextLabel && child.userData.textCanvas && child.material && child.material.map) {
                const origHex = child.userData.dxfOrigColor !== undefined ? child.userData.dxfOrigColor : 0xf0f4f8;
                const rr = ((origHex >> 16) & 255) / 255;
                const gg = ((origHex >> 8) & 255) / 255;
                const bb = (origHex & 255) / 255;
                let cssColor = '#' + origHex.toString(16).padStart(6, '0');
                if (isLight && (0.299 * rr + 0.587 * gg + 0.114 * bb) > 0.65) {
                    cssColor = '#1a2438';
                }
                const canvas = child.userData.textCanvas;
                const ctx = canvas.getContext('2d');
                ctx.clearRect(0, 0, canvas.width, canvas.height);
                ctx.font = child.userData.textFontSpec;
                ctx.textBaseline = 'top';
                ctx.textAlign = 'left';
                ctx.fillStyle = cssColor;
                const lines = child.userData.textLines || [];
                for (let i = 0; i < lines.length; i++) {
                    ctx.fillText(lines[i], child.userData.textPadX, child.userData.textPadY + i * child.userData.textLineH);
                }
                child.material.map.needsUpdate = true;
            }
        });
    }

    onWindowResize() {
        const width = this.container.clientWidth || window.innerWidth;
        const height = this.container.clientHeight || window.innerHeight;
        if (this.perspectiveCamera) {
            this.perspectiveCamera.aspect = width / Math.max(height, 1);
            this.perspectiveCamera.updateProjectionMatrix();
        }
        this.updateOrthoFrustum(width, height);
        this.renderer.setSize(width, height);
        this.requestRender();
    }

    // Load 3D model from URL / local file path
    async loadModel(filePath, displayName) {
        const currentGen = ++this.loadGeneration;
        if (this._edgeTimer !== null) {
            clearTimeout(this._edgeTimer);
            this._edgeTimer = null;
        }

        let fileUrl = filePath;
        if (!fileUrl.startsWith('file://') && !fileUrl.startsWith('http://') && !fileUrl.startsWith('https://') && !fileUrl.startsWith('blob:')) {
            fileUrl = fileUrl.replace(/\\/g, '/');
            if (/^[a-zA-Z]:/.test(fileUrl)) {
                fileUrl = 'file:///' + fileUrl;
            }
        }

        const rawName = displayName || filePath.split(/[?#]/)[0].split(/[\/\\]/).pop();
        this.showLoader(`加载中: ${rawName}...`);
        const cleanPathForExt = (filePath.startsWith('blob:') ? rawName : filePath).split(/[?#]/)[0].split(/[\/\\]/).pop();
        const ext = (cleanPathForExt.split('.').pop() || '').toLowerCase();

        const onProgress = (xhr) => {
            if (currentGen !== this.loadGeneration) return;
            if (xhr && xhr.lengthComputable) {
                const percent = Math.round((xhr.loaded / xhr.total) * 100);
                this.updateLoaderText(`加载中: ${percent}%`);
            }
        };

        const onError = (error) => {
            if (currentGen !== this.loadGeneration) return;
            console.error("加载模型失败:", error);
            this.hideLoader();
            this.showToast("模型加载失败，请检查文件格式或损坏状态");
        };

        try {
            const supported = await this.ensureLoaderForExt(ext);
            if (currentGen !== this.loadGeneration) return;
            if (!supported) {
                this.hideLoader();
                this.showToast(`暂不支持直接在视口解析 .${ext}`);
                return;
            }

            switch (ext) {
                case 'stl':
                    new THREE.STLLoader().load(fileUrl, (geometry) => {
                        if (currentGen !== this.loadGeneration) {
                            geometry.dispose();
                            return;
                        }
                        const material = this.createDefaultMaterial();
                        const mesh = new THREE.Mesh(geometry, material);
                        this.setModel(mesh, rawName, ext);
                    }, onProgress, onError);
                    break;

                case 'obj':
                    new THREE.OBJLoader().load(fileUrl, (object) => {
                        if (currentGen !== this.loadGeneration) {
                            this.disposeHierarchy(object);
                            return;
                        }
                        this.setModel(object, rawName, ext);
                    }, onProgress, onError);
                    break;

                case 'glb':
                case 'gltf':
                    new THREE.GLTFLoader().load(fileUrl, (gltf) => {
                        if (currentGen !== this.loadGeneration) {
                            this.disposeHierarchy(gltf.scene);
                            return;
                        }
                        this.setModel(gltf.scene, rawName, ext);
                    }, onProgress, onError);
                    break;

                case '3mf':
                    new THREE.ThreeMFLoader().load(fileUrl, (object) => {
                        if (currentGen !== this.loadGeneration) {
                            this.disposeHierarchy(object);
                            return;
                        }
                        this.setModel(object, rawName, ext);
                    }, onProgress, onError);
                    break;

                case 'fbx':
                    new THREE.FBXLoader().load(fileUrl, (object) => {
                        if (currentGen !== this.loadGeneration) {
                            this.disposeHierarchy(object);
                            return;
                        }
                        this.setModel(object, rawName, ext);
                    }, onProgress, onError);
                    break;

                case 'ply':
                    new THREE.PLYLoader().load(fileUrl, (geometry) => {
                        if (currentGen !== this.loadGeneration) {
                            geometry.dispose();
                            return;
                        }
                        let material;
                        if (geometry.hasAttribute('color')) {
                            material = new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 0.45, metalness: 0.2, side: THREE.DoubleSide });
                        } else {
                            material = this.createDefaultMaterial();
                        }
                        const mesh = new THREE.Mesh(geometry, material);
                        this.setModel(mesh, rawName, ext);
                    }, onProgress, onError);
                    break;

                case 'gcode':
                    new THREE.GCodeLoader().load(fileUrl, (object) => {
                        if (currentGen !== this.loadGeneration) {
                            this.disposeHierarchy(object);
                            return;
                        }
                        this.setModel(object, rawName, ext);
                    }, onProgress, onError);
                    break;

                case 'dae':
                    new THREE.ColladaLoader().load(fileUrl, (collada) => {
                        if (currentGen !== this.loadGeneration) {
                            this.disposeHierarchy(collada.scene);
                            return;
                        }
                        this.setModel(collada.scene, rawName, ext);
                    }, onProgress, onError);
                    break;

                case '3ds':
                    new THREE.TDSLoader().load(fileUrl, (object) => {
                        if (currentGen !== this.loadGeneration) {
                            this.disposeHierarchy(object);
                            return;
                        }
                        this.setModel(object, rawName, ext);
                    }, onProgress, onError);
                    break;

                case 'dxf':
                    new THREE.DXFLoader().load(fileUrl, (object) => {
                        if (currentGen !== this.loadGeneration) {
                            this.disposeHierarchy(object);
                            return;
                        }
                        this.setModel(object, rawName, ext);
                    }, onProgress, onError);
                    break;

                case 'pcd':
                    new THREE.PCDLoader().load(fileUrl, (points) => {
                        if (currentGen !== this.loadGeneration) {
                            this.disposeHierarchy(points);
                            return;
                        }
                        if (points.material) {
                            points.material.size = Math.max(1, (this.modelRadius || 100) * 0.005);
                        }
                        this.setModel(points, rawName, ext);
                    }, onProgress, onError);
                    break;

                default:
                    this.hideLoader();
                    this.showToast(`暂不支持直接在视口解析 .${ext}`);
                    break;
            }
        } catch (err) {
            onError(err);
        }
    }

    // Set model into scene and calculate stats
    setModel(object, displayName, ext = '') {
        this.currentExt = (ext || '').toLowerCase();
        this.drawingRotationDeg = 0;
        if (this._edgeTimer !== null) {
            clearTimeout(this._edgeTimer);
            this._edgeTimer = null;
        }
        if (this.edgeLines) {
            this.scene.remove(this.edgeLines);
            this.disposeHierarchy(this.edgeLines);
            this.edgeLines = null;
        }
        if (this.currentModel) {
            this.scene.remove(this.currentModel);
            this.disposeHierarchy(this.currentModel);
            this.currentModel = null;
        }

        this.currentModel = object;
        this.scene.add(this.currentModel);

        // Normalize materials & gather statistics
        let vertexCount = 0;
        let faceCount = 0;

        this.currentModel.traverse((child) => {
            if (child.isMesh) {
                const isTextLabel = !!(child.userData && child.userData.isTextLabel);
                if (!isTextLabel) {
                    if (Array.isArray(child.material)) {
                        child.material = child.material.map((m) => {
                            if (!m) return this.createDefaultMaterial();
                            if (!m.map && m.type === 'MeshBasicMaterial') return this.createDefaultMaterial();
                            m.side = THREE.DoubleSide;
                            return m;
                        });
                    } else if (!child.material || (!child.material.map && child.material.type === 'MeshBasicMaterial')) {
                        child.material = this.createDefaultMaterial();
                    } else {
                        child.material.side = THREE.DoubleSide;
                    }
                }

                if (child.geometry && !isTextLabel) {
                    if (child.geometry.attributes && child.geometry.attributes.position) {
                        vertexCount += child.geometry.attributes.position.count;
                    }
                    if (child.geometry.index) {
                        faceCount += child.geometry.index.count / 3;
                    } else if (child.geometry.attributes && child.geometry.attributes.position) {
                        faceCount += child.geometry.attributes.position.count / 3;
                    }
                }
            } else if (child.isLine || child.isLineSegments) {
                if (child.material) {
                    if (child.material.color && (child.material.color.getHex() === 0x3300ff || child.material.color.getHex() === 0x000000)) {
                        child.material.color.setHex(0x00d2ff);
                    }
                    if (child.material.linewidth !== undefined) {
                        child.material.linewidth = 2;
                    }
                } else {
                    child.material = new THREE.LineBasicMaterial({ color: 0x00d2ff, linewidth: 2 });
                }
                if (child.geometry && child.geometry.attributes && child.geometry.attributes.position) {
                    vertexCount += child.geometry.attributes.position.count;
                }
            } else if (child.isPoints) {
                if (child.geometry && child.geometry.attributes && child.geometry.attributes.position) {
                    vertexCount += child.geometry.attributes.position.count;
                }
            }
        });

        // Compute Bounding Box
        const bbox = new THREE.Box3().setFromObject(this.currentModel);
        this.modelBBox = bbox;
        const size = new THREE.Vector3();
        bbox.getSize(size);
        bbox.getCenter(this.modelCenter);
        this.modelRadius = Math.max(size.x, size.y, size.z) || 100;

        // Position ground grid just below the model
        this.createEnvironmentHelpers(this.modelRadius);
        if (this.gridHelper) {
            this.gridHelper.position.y = bbox.min.y - (size.y * 0.01);
        }

        // Detect flat 2D DXF drawings and switch to dedicated orthographic planar mode
        const maxXY = Math.max(size.x, size.y, 1e-6);
        const isFlat2D = (this.currentExt === 'dxf' || (object.userData && object.userData.isDXF)) && (size.z <= maxXY * 0.01);
        this.setViewMode2D(isFlat2D, true);

        // Configure perspective camera clipping bounds (standard 24-bit depth range)
        const r = Math.max(this.modelRadius, 0.01);
        this.controls.minDistance = Math.max(r * 0.005, 0.001);
        this.controls.maxDistance = Math.max(r * 50, 10000);
        this.perspectiveCamera.near = Math.max(r * 0.001, 0.001);
        this.perspectiveCamera.far = Math.max(r * 150, 10000);
        this.perspectiveCamera.updateProjectionMatrix();

        // Apply contrast adjustment if DXF opened under light theme
        this.applyDxfThemeColors();

        // Defer edge lines generation for 3D meshes so first frame renders immediately
        if (!isFlat2D) {
            const edgeGen = this.loadGeneration;
            this._edgeTimer = setTimeout(() => {
                this._edgeTimer = null;
                this.generateEdgeLines(edgeGen);
            }, 40);
        }

        // Collect model components / DXF layers for Tree drawer
        this.modelComponents = [];
        this.selectedComponentId = null;
        this.clearHighlight();
        let partIndex = 1;
        this.currentModel.traverse((child) => {
            if (child.userData && child.userData.skipModelTree) return;
            if (child.userData && child.userData.isTextGroup) {
                const count = child.children ? child.children.length : 0;
                const comp = {
                    id: this.modelComponents.length,
                    name: child.name || 'DXF 文字与标注',
                    object: child,
                    faceCount: 0,
                    vertexCount: count,
                    type: 'text',
                    visible: child.visible !== false
                };
                child.userData.componentId = comp.id;
                this.modelComponents.push(comp);
                return;
            }
            if (child.isMesh || child.isLine || child.isLineSegments || child.isPoints) {
                let pFaces = 0;
                let pVerts = 0;
                if (child.geometry) {
                    if (child.geometry.attributes && child.geometry.attributes.position) {
                        pVerts = child.geometry.attributes.position.count;
                    }
                    if (child.geometry.index) {
                        pFaces = child.geometry.index.count / 3;
                    } else if (child.geometry.attributes && child.geometry.attributes.position && child.isMesh) {
                        pFaces = child.geometry.attributes.position.count / 3;
                    }
                }
                const rawName = (child.name && child.name.trim() !== '') ? child.name : (child.isPoints ? `点云 #${partIndex++}` : `部件 #${partIndex++}`);
                const comp = {
                    id: this.modelComponents.length,
                    name: rawName,
                    object: child,
                    faceCount: Math.round(pFaces),
                    vertexCount: Math.round(pVerts),
                    type: child.isMesh ? 'mesh' : (child.isPoints ? 'points' : 'line'),
                    visible: child.visible !== false
                };
                child.userData.componentId = comp.id;
                this.modelComponents.push(comp);
            }
        });
        this.buildModelTreeUI();

        // Fit Camera View
        this.fitView();

        // Bounding Box Dimensions
        if (this.showDimensions) {
            this.buildDimensionAnnotations();
        }

        // Update UI Panel
        const fileName = displayName ? displayName.split(/[\/\\]/).pop() : "3D Model";
        this.updateInfoPanel({
            name: fileName,
            sizeX: size.x.toFixed(2),
            sizeY: size.y.toFixed(2),
            sizeZ: this.is2DMode ? null : size.z.toFixed(2),
            vertices: Math.round(vertexCount).toLocaleString(),
            faces: Math.round(faceCount).toLocaleString()
        });

        this.hideLoader();
        this.requestRender();
    }

    createDefaultMaterial() {
        return new THREE.MeshStandardMaterial({
            color: 0x90a4ae,
            metalness: 0.25,
            roughness: 0.45,
            side: THREE.DoubleSide
        });
    }

    generateEdgeLines(expectedGen) {
        if (expectedGen !== undefined && expectedGen !== this.loadGeneration) return;
        if (this.edgeLines) {
            this.scene.remove(this.edgeLines);
            this.disposeHierarchy(this.edgeLines);
            this.edgeLines = null;
        }

        if (this.renderMode !== 'shaded_edges' || !this.currentModel) {
            this.requestRender();
            return;
        }

        const edgeGroup = new THREE.Group();
        let totalEdgeFaces = 0;
        const MAX_MESH_FACES = 20000;
        const MAX_TOTAL_EDGE_FACES = 40000;

        this.currentModel.traverse((child) => {
            if (child.isMesh && child.geometry && !(child.userData && child.userData.isTextLabel)) {
                let pFaces = 0;
                if (child.geometry.index) {
                    pFaces = child.geometry.index.count / 3;
                } else if (child.geometry.attributes && child.geometry.attributes.position) {
                    pFaces = child.geometry.attributes.position.count / 3;
                }
                if (pFaces > MAX_MESH_FACES || (totalEdgeFaces + pFaces) > MAX_TOTAL_EDGE_FACES) {
                    return;
                }
                totalEdgeFaces += pFaces;

                const edgesGeometry = new THREE.EdgesGeometry(child.geometry, 28);
                const line = new THREE.LineSegments(
                    edgesGeometry,
                    new THREE.LineBasicMaterial({ color: 0x2e3440, linewidth: 1 })
                );
                line.matrix = child.matrixWorld;
                line.matrixAutoUpdate = false;
                line.userData.sourceObject = child;
                edgeGroup.add(line);
            }
        });

        this.edgeLines = edgeGroup;
        if (this.renderMode === 'shaded_edges' && this.edgeLines.children.length > 0) {
            this.scene.add(this.edgeLines);
        }
        this.requestRender();
    }

    // Set Render Mode: 'shaded', 'shaded_edges', 'wireframe'
    setRenderMode(mode) {
        this.renderMode = mode;
        if (!this.currentModel) return;

        if (this.edgeLines) {
            if (mode === 'shaded_edges') {
                this.scene.add(this.edgeLines);
            } else {
                this.scene.remove(this.edgeLines);
            }
        }

        this.currentModel.traverse((child) => {
            if (child.isMesh && child.material) {
                const mats = Array.isArray(child.material) ? child.material : [child.material];
                mats.forEach((mat) => {
                    if (mat) mat.wireframe = (mode === 'wireframe');
                });
            }
        });
        if (mode === 'shaded_edges' && (!this.edgeLines || this.edgeLines.children.length === 0)) {
            this.generateEdgeLines(this.loadGeneration);
        }
        this.requestRender();
    }

    // Preset Views
    setView(viewType) {
        if (!this.modelBBox) return;

        const center = this.modelCenter;
        const dist = (this.modelRadius || 100) * 1.8;

        switch (viewType) {
            case 'iso':
                this.camera.position.set(center.x + dist * 0.7, center.y + dist * 0.6, center.z + dist * 0.7);
                break;
            case 'top':
                this.camera.position.set(center.x, center.y + dist * 1.5, center.z + 0.0001);
                break;
            case 'front':
                this.camera.position.set(center.x, center.y, center.z + dist * 1.5);
                break;
            case 'right':
                this.camera.position.set(center.x + dist * 1.5, center.y, center.z);
                break;
        }

        this.controls.target.copy(center);
        this.controls.update();
        this.requestRender();
    }

    fitView() {
        if (!this.modelBBox) return;

        if (this.is2DMode && this.orthoCamera) {
            const bbox = this.currentModel ? new THREE.Box3().setFromObject(this.currentModel) : this.modelBBox;
            const size = new THREE.Vector3();
            const center = new THREE.Vector3();
            bbox.getSize(size);
            bbox.getCenter(center);
            const maxXY = Math.max(size.x, size.y, 1);

            const width = this.container.clientWidth || window.innerWidth;
            const height = this.container.clientHeight || window.innerHeight;
            const aspect = width / Math.max(height, 1);

            this.orthoBaseHeight = Math.max(size.y * 1.18, (size.x * 1.12) / aspect, 1);
            this.updateOrthoFrustum(width, height);
            this.orthoCamera.zoom = 1;
            this.orthoCamera.near = 0.1;
            this.orthoCamera.far = Math.max(maxXY * 10, 10000);
            this.orthoCamera.up.set(0, 1, 0);
            this.orthoCamera.position.set(center.x, center.y, center.z + Math.max(maxXY, 100));
            this.orthoCamera.lookAt(center);
            this.orthoCamera.updateProjectionMatrix();

            this.controls.target.copy(center);
            this.controls.update();
            this.requestRender();
            return;
        }

        const center = this.modelCenter;
        const maxDim = this.modelRadius || 100;

        // Ensure distance limits accommodate this model scale dynamically
        this.controls.minDistance = Math.max(maxDim * 0.005, 0.001);
        this.controls.maxDistance = Math.max(maxDim * 50, 10000);
        this.perspectiveCamera.near = Math.max(maxDim * 0.001, 0.001);
        this.perspectiveCamera.far = Math.max(maxDim * 150, 10000);
        this.perspectiveCamera.updateProjectionMatrix();

        const fov = this.perspectiveCamera.fov * (Math.PI / 180);
        let cameraZ = Math.abs(maxDim / 2 / Math.tan(fov / 2)) * 1.8;

        this.perspectiveCamera.position.set(center.x + cameraZ * 0.7, center.y + cameraZ * 0.6, center.z + cameraZ * 0.7);
        this.perspectiveCamera.lookAt(center);
        this.controls.target.copy(center);
        this.controls.update();
        this.requestRender();
    }

    setupEventListeners() {
        // Render mode buttons
        document.querySelectorAll('[data-render-mode]').forEach(btn => {
            btn.addEventListener('click', (e) => {
                document.querySelectorAll('[data-render-mode]').forEach(b => b.classList.remove('active'));
                btn.classList.add('active');
                this.setRenderMode(btn.dataset.renderMode);
            });
        });

        // View preset buttons
        document.querySelectorAll('[data-view]').forEach(btn => {
            btn.addEventListener('click', () => {
                this.setView(btn.dataset.view);
            });
        });

        // Fit view button
        const fitBtn = document.getElementById('btn-fit');
        if (fitBtn) {
            fitBtn.addEventListener('click', () => this.fitView());
        }

        // 2D Planar Mode controls
        const mode2DBtn = document.getElementById('btn-mode-2d-toggle');
        if (mode2DBtn) {
            mode2DBtn.addEventListener('click', () => {
                this.setViewMode2D(false);
                const t = I18N[this.lang || 'zh'];
                this.showToast(t.toast_mode_3d);
            });
        }
        const back2DBtn = document.getElementById('btn-back-to-2d');
        if (back2DBtn) {
            back2DBtn.addEventListener('click', () => {
                this.setViewMode2D(true);
                const t = I18N[this.lang || 'zh'];
                this.showToast(t.toast_mode_2d);
            });
        }
        const fit2DBtn = document.getElementById('btn-fit-2d');
        if (fit2DBtn) {
            fit2DBtn.addEventListener('click', () => this.fitView());
        }
        const rot2DBtn = document.getElementById('btn-rotate-2d');
        if (rot2DBtn) {
            rot2DBtn.addEventListener('click', () => this.rotate2D(90));
        }

        // Bounding Box Dimensions button
        const dimBtn = document.getElementById('btn-dimensions');
        if (dimBtn) {
            dimBtn.addEventListener('click', () => {
                this.showDimensions = !this.showDimensions;
                dimBtn.classList.toggle('active', this.showDimensions);
                this.buildDimensionAnnotations();
                const t = I18N[this.lang || 'zh'];
                this.showToast(this.showDimensions ? t.toast_dim_on : t.toast_dim_off);
            });
        }

        // Measurement button
        const measureBtn = document.getElementById('btn-measure');
        if (measureBtn) {
            measureBtn.addEventListener('click', () => this.toggleMeasure());
        }
        const measureClearBtn = document.getElementById('btn-measure-clear');
        if (measureClearBtn) {
            measureClearBtn.addEventListener('click', () => this.clearMeasure());
        }
        const measureCloseBtn = document.getElementById('btn-measure-close');
        if (measureCloseBtn) {
            measureCloseBtn.addEventListener('click', () => this.toggleMeasure(false));
        }

        // Section button & controls
        const sectionBtn = document.getElementById('btn-section');
        if (sectionBtn) {
            sectionBtn.addEventListener('click', () => this.toggleSection());
        }
        document.querySelectorAll('#section-bar [data-axis]').forEach(b => {
            b.addEventListener('click', () => this.setSectionAxis(b.dataset.axis));
        });
        const secSlider = document.getElementById('sec-slider');
        if (secSlider) {
            secSlider.addEventListener('input', (e) => {
                this.sectionSliderVal = parseFloat(e.target.value);
                this.updateSectionPlane();
            });
        }
        const secInvert = document.getElementById('sec-invert');
        if (secInvert) {
            secInvert.addEventListener('click', () => {
                this.sectionInvert = !this.sectionInvert;
                secInvert.classList.toggle('active', this.sectionInvert);
                this.updateSectionPlane();
            });
        }
        const secCloseBtn = document.getElementById('btn-section-close');
        if (secCloseBtn) {
            secCloseBtn.addEventListener('click', () => this.toggleSection(false));
        }

        // Model Tree Drawer toggle & actions
        const treeBtn = document.getElementById('btn-tree');
        const treeDrawer = document.getElementById('tree-drawer');
        if (treeBtn && treeDrawer) {
            treeBtn.addEventListener('click', () => {
                treeDrawer.classList.toggle('hidden');
                treeBtn.classList.toggle('active', !treeDrawer.classList.contains('hidden'));
            });
        }
        const treeCloseBtn = document.getElementById('btn-tree-close');
        if (treeCloseBtn && treeDrawer) {
            treeCloseBtn.addEventListener('click', () => {
                treeDrawer.classList.add('hidden');
                if (treeBtn) treeBtn.classList.remove('active');
            });
        }
        const treeResetBtn = document.getElementById('btn-tree-isolate-reset');
        if (treeResetBtn) {
            treeResetBtn.addEventListener('click', () => this.isolateReset());
        }
        const treeSearch = document.getElementById('tree-search-input');
        if (treeSearch) {
            treeSearch.addEventListener('input', (e) => {
                this.treeSearchFilter = e.target.value.trim();
                this.buildModelTreeUI();
            });
        }

        // Prevent toolbar clicks from interacting with WebGL canvas / OrbitControls
        const topToolbar = document.getElementById('top-toolbar');
        if (topToolbar) {
            topToolbar.addEventListener('pointerdown', (e) => e.stopPropagation());
            topToolbar.addEventListener('mousedown', (e) => e.stopPropagation());
        }

        // Custom DOM dropdowns (reliable inside Explorer prevhost WebView2)
        const closeAllDropdowns = () => {
            document.querySelectorAll('.custom-dropdown.open').forEach((dd) => {
                dd.classList.remove('open');
                const trig = dd.querySelector('.dropdown-trigger');
                if (trig) trig.setAttribute('aria-expanded', 'false');
            });
        };

        const bindDropdown = (dropdownId, triggerId) => {
            const dd = document.getElementById(dropdownId);
            const trig = document.getElementById(triggerId);
            if (!dd || !trig) return;
            trig.addEventListener('click', (e) => {
                e.preventDefault();
                e.stopPropagation();
                const willOpen = !dd.classList.contains('open');
                closeAllDropdowns();
                if (willOpen) {
                    dd.classList.add('open');
                    trig.setAttribute('aria-expanded', 'true');
                }
            });
        };

        bindDropdown('theme-dropdown', 'theme-trigger');
        bindDropdown('lang-dropdown', 'lang-trigger');

        document.querySelectorAll('.dropdown-option[data-theme-value]').forEach((opt) => {
            opt.addEventListener('click', (e) => {
                e.preventDefault();
                e.stopPropagation();
                this.setTheme(opt.dataset.themeValue, true);
                closeAllDropdowns();
            });
        });

        document.querySelectorAll('.dropdown-option[data-lang-value]').forEach((opt) => {
            opt.addEventListener('click', (e) => {
                e.preventDefault();
                e.stopPropagation();
                this.setLanguage(opt.dataset.langValue, true);
                closeAllDropdowns();
            });
        });

        document.addEventListener('pointerdown', (e) => {
            if (!e.target.closest || !e.target.closest('.custom-dropdown')) {
                closeAllDropdowns();
            }
        });
        document.addEventListener('keydown', (e) => {
            if (e.key === 'Escape') closeAllDropdowns();
        });

        // Canvas click for measuring
        this.renderer.domElement.addEventListener('pointerdown', (e) => this.onCanvasClick(e));

        // Drag & Drop local file support
        window.addEventListener('dragover', (e) => e.preventDefault());
        window.addEventListener('drop', (e) => {
            e.preventDefault();
            if (e.dataTransfer.files.length > 0) {
                if (this._activeBlobUrl) {
                    URL.revokeObjectURL(this._activeBlobUrl);
                    this._activeBlobUrl = null;
                }
                const file = e.dataTransfer.files[0];
                const url = URL.createObjectURL(file);
                this._activeBlobUrl = url;
                this.loadModel(url, file.name);
            }
        });

        // WebView2 host message listener
        if (window.chrome && window.chrome.webview) {
            window.chrome.webview.addEventListener('message', (event) => {
                let data = event.data;
                if (typeof data === 'string') {
                    const trimmed = data.trim();
                    if (trimmed.startsWith('{')) {
                        try { data = JSON.parse(trimmed); } catch (_) { }
                    } else {
                        this.loadModel(data);
                        return;
                    }
                }
                if (data && data.action === 'load' && data.path) {
                    this.loadModel(data.path, data.name);
                } else if (data && data.action === 'error') {
                    this.hideLoader();
                    this.showToast(`模型转换失败: ${data.name || ''}`);
                }
            });
        }
    }

    toggleMeasure(enable) {
        this.isMeasuring = (enable !== undefined) ? enable : !this.isMeasuring;
        const bar = document.getElementById('measure-bar');
        const btn = document.getElementById('btn-measure');
        if (this.isMeasuring) {
            bar.classList.add('active');
            btn.classList.add('active');
            this.clearMeasure();
        } else {
            bar.classList.remove('active');
            btn.classList.remove('active');
            this.clearMeasure();
        }
    }

    clearMeasure() {
        this.measurePoints = [];
        this.measureMarkers.forEach(m => {
            this.scene.remove(m);
            if (m.geometry) m.geometry.dispose();
            if (m.material) m.material.dispose();
        });
        this.measureMarkers = [];
        if (this.measureLine) {
            this.scene.remove(this.measureLine);
            if (this.measureLine.geometry) this.measureLine.geometry.dispose();
            if (this.measureLine.material) this.measureLine.material.dispose();
            this.measureLine = null;
        }
        const res = document.getElementById('measure-result');
        if (res) res.innerText = "点击模型拾取两点";
        this.requestRender();
    }

    onCanvasClick(event) {
        if (!this.isMeasuring || !this.currentModel) return;

        const rect = this.renderer.domElement.getBoundingClientRect();
        this.mouse.x = ((event.clientX - rect.left) / rect.width) * 2 - 1;
        this.mouse.y = -((event.clientY - rect.top) / rect.height) * 2 + 1;

        this.raycaster.setFromCamera(this.mouse, this.camera);
        const zoomFactor = (this.is2DMode && this.orthoCamera) ? Math.max(this.orthoCamera.zoom || 1, 0.05) : 1;
        this.raycaster.params.Line.threshold = Math.max((this.modelRadius || 100) * 0.012 / zoomFactor, 0.1);
        const intersects = this.raycaster.intersectObject(this.currentModel, true);

        if (intersects.length > 0) {
            this.addMeasurePoint(intersects[0].point);
        } else if (this.is2DMode) {
            const plane = new THREE.Plane(new THREE.Vector3(0, 0, 1), -this.modelCenter.z);
            const hit = new THREE.Vector3();
            if (this.raycaster.ray.intersectPlane(plane, hit)) {
                this.addMeasurePoint(hit);
            }
        }
    }

    addMeasurePoint(pt) {
        if (this.measurePoints.length >= 2) {
            this.clearMeasure();
        }

        this.measurePoints.push(pt);

        const markerGeom = new THREE.SphereGeometry(this.modelRadius * 0.015, 16, 16);
        const markerMat = new THREE.MeshBasicMaterial({ color: 0xebcb8b });
        const marker = new THREE.Mesh(markerGeom, markerMat);
        marker.position.copy(pt);
        this.scene.add(marker);
        this.measureMarkers.push(marker);

        if (this.measurePoints.length === 2) {
            const p1 = this.measurePoints[0];
            const p2 = this.measurePoints[1];
            const dist = p1.distanceTo(p2);
            const dx = Math.abs(p2.x - p1.x);
            const dy = Math.abs(p2.y - p1.y);
            const dz = Math.abs(p2.z - p1.z);

            const lineGeom = new THREE.BufferGeometry().setFromPoints([p1, p2]);
            const lineMat = new THREE.LineBasicMaterial({ color: 0xa3be8c, linewidth: 2 });
            this.measureLine = new THREE.Line(lineGeom, lineMat);
            this.scene.add(this.measureLine);

            const res = document.getElementById('measure-result');
            if (res) {
                res.innerText = `${dist.toFixed(2)} mm (ΔX: ${dx.toFixed(2)}, ΔY: ${dy.toFixed(2)}, ΔZ: ${dz.toFixed(2)})`;
            }
        } else {
            const res = document.getElementById('measure-result');
            if (res) res.innerText = "已拾取第 1 点，请点击第 2 点...";
        }
        this.requestRender();
    }

    toggleSection(enable) {
        this.isSectioning = (enable !== undefined) ? enable : !this.isSectioning;
        const bar = document.getElementById('section-bar');
        const btn = document.getElementById('btn-section');
        if (this.isSectioning) {
            bar.classList.add('active');
            btn.classList.add('active');
            this.updateSectionPlane();
        } else {
            bar.classList.remove('active');
            btn.classList.remove('active');
            this.disableSectionPlane();
        }
    }

    setSectionAxis(axis) {
        this.sectionAxis = axis;
        document.querySelectorAll('#section-bar [data-axis]').forEach(b => b.classList.remove('active'));
        const activeBtn = document.querySelector(`#section-bar [data-axis="${axis}"]`);
        if (activeBtn) activeBtn.classList.add('active');
        this.updateSectionPlane();
    }

    updateSectionPlane() {
        if (!this.modelBBox || !this.isSectioning) return;

        let normal = new THREE.Vector3();
        let minVal = 0, maxVal = 0;
        if (this.sectionAxis === 'x') {
            normal.set(this.sectionInvert ? -1 : 1, 0, 0);
            minVal = this.modelBBox.min.x;
            maxVal = this.modelBBox.max.x;
        } else if (this.sectionAxis === 'y') {
            normal.set(0, this.sectionInvert ? -1 : 1, 0);
            minVal = this.modelBBox.min.y;
            maxVal = this.modelBBox.max.y;
        } else if (this.sectionAxis === 'z') {
            normal.set(0, 0, this.sectionInvert ? -1 : 1);
            minVal = this.modelBBox.min.z;
            maxVal = this.modelBBox.max.z;
        }

        const t = this.sectionSliderVal / 100.0;
        const currentCoord = minVal + (maxVal - minVal) * t;

        const constant = -(normal.x * (this.sectionAxis === 'x' ? currentCoord : 0) +
                           normal.y * (this.sectionAxis === 'y' ? currentCoord : 0) +
                           normal.z * (this.sectionAxis === 'z' ? currentCoord : 0));

        this.clipPlane.normal.copy(normal);
        this.clipPlane.constant = constant;

        this.applyClippingPlanes([this.clipPlane]);
    }

    disableSectionPlane() {
        this.applyClippingPlanes([]);
    }

    applyClippingPlanes(planes) {
        if (!this.currentModel) return;
        this.currentModel.traverse((child) => {
            if (child.isMesh && child.material) {
                const mats = Array.isArray(child.material) ? child.material : [child.material];
                mats.forEach((mat) => {
                    if (!mat) return;
                    mat.clippingPlanes = planes;
                    mat.clipShadows = true;
                    mat.needsUpdate = true;
                });
            }
        });
        this.requestRender();
    }

    checkUrlParameters() {
        const params = new URLSearchParams(window.location.search);
        const file = params.get('file');
        const displayName = params.get('name');
        const loading = params.get('loading');
        if (file) {
            this.loadModel(file, displayName || undefined);
        } else if (loading === '1') {
            const label = displayName || '模型';
            this.showLoader(`正在解析: ${label}...`);
            this.updateInfoPanel({
                name: label,
                sizeX: "--",
                sizeY: "--",
                sizeZ: "--",
                vertices: "--",
                faces: "--"
            });
        } else {
            // Display empty welcome guide
            this.hideLoader();
            this.updateInfoPanel({
                name: "ModelPeek 就绪",
                sizeX: "--",
                sizeY: "--",
                sizeZ: "--",
                vertices: "--",
                faces: "--"
            });
        }
    }

    showLoader(text) {
        const overlay = document.getElementById('loader-overlay');
        const label = document.getElementById('loader-text');
        if (overlay) overlay.style.display = 'flex';
        if (label) label.innerText = text;
    }

    updateLoaderText(text) {
        const label = document.getElementById('loader-text');
        if (label) label.innerText = text;
    }

    hideLoader() {
        const overlay = document.getElementById('loader-overlay');
        if (overlay) overlay.style.display = 'none';
    }

    showToast(msg) {
        const toast = document.getElementById('toast');
        if (toast) {
            toast.textContent = msg;
            toast.style.display = 'block';
            if (this._toastTimer) {
                clearTimeout(this._toastTimer);
            }
            this._toastTimer = setTimeout(() => {
                toast.style.display = 'none';
                this._toastTimer = null;
            }, 3500);
        }
    }

    buildModelTreeUI() {
        const countSpan = document.getElementById('tree-count');
        if (countSpan) countSpan.textContent = this.modelComponents.length;

        const listEl = document.getElementById('tree-list');
        if (!listEl) return;
        listEl.innerHTML = '';

        if (this.modelComponents.length === 0) {
            listEl.innerHTML = '<div style="padding:10px;text-align:center;color:#6c7a89;font-size:11px;">无独立子部件</div>';
            return;
        }

        const filterText = (this.treeSearchFilter || '').toLowerCase();

        this.modelComponents.forEach((comp) => {
            if (filterText && !comp.name.toLowerCase().includes(filterText)) {
                return;
            }

            const item = document.createElement('div');
            item.className = 'tree-item' + (this.selectedComponentId === comp.id ? ' active' : '') + (!comp.visible ? ' hidden-part' : '');
            item.dataset.id = comp.id;

            const eye = document.createElement('span');
            eye.className = 'tree-eye';
            eye.textContent = comp.visible ? '👁️' : '🚫';
            eye.title = comp.visible ? '隐藏该部件' : '显示该部件';
            eye.addEventListener('click', (e) => {
                e.stopPropagation();
                this.toggleComponentVisibility(comp.id);
            });

            const name = document.createElement('span');
            name.className = 'tree-item-name';
            name.textContent = comp.name;
            name.title = comp.name;

            const badge = document.createElement('span');
            badge.className = 'tree-badge';
            badge.textContent = comp.type === 'text' ? `${comp.vertexCount}条` : (comp.faceCount > 0 ? `${comp.faceCount}面` : `${comp.vertexCount}点`);

            item.appendChild(eye);
            item.appendChild(name);
            item.appendChild(badge);

            item.addEventListener('click', () => {
                this.selectComponent(comp.id);
            });

            listEl.appendChild(item);
        });
    }

    toggleComponentVisibility(id) {
        const comp = this.modelComponents.find(c => c.id === id);
        if (!comp) return;

        comp.visible = !comp.visible;
        comp.object.visible = comp.visible;

        if (this.edgeLines) {
            this.edgeLines.traverse((edgeChild) => {
                if (edgeChild.userData && edgeChild.userData.sourceObject === comp.object) {
                    edgeChild.visible = comp.visible;
                }
            });
        }

        this.buildModelTreeUI();
        this.requestRender();
    }

    selectComponent(id) {
        const t = I18N[this.lang || 'zh'];
        if (this.selectedComponentId === id) {
            this.selectedComponentId = null;
            this.clearHighlight();
            const statusEl = document.getElementById('tree-status');
            if (statusEl) {
                statusEl.textContent = '';
                const sp = document.createElement('span');
                sp.textContent = t.tree_status;
                statusEl.appendChild(sp);
            }
            this.buildModelTreeUI();
            return;
        }

        this.selectedComponentId = id;
        const comp = this.modelComponents.find(c => c.id === id);
        if (!comp) return;

        this.highlightComponent(comp.object);

        const statusEl = document.getElementById('tree-status');
        if (statusEl) {
            const compBBox = new THREE.Box3().setFromObject(comp.object);
            const compSize = new THREE.Vector3();
            compBBox.getSize(compSize);
            statusEl.textContent = '';
            const sp = document.createElement('span');
            sp.appendChild(document.createTextNode('选中: '));
            const b = document.createElement('b');
            b.textContent = comp.name;
            sp.appendChild(b);
            sp.appendChild(document.createTextNode(` (${compSize.x.toFixed(1)}×${compSize.y.toFixed(1)}×${compSize.z.toFixed(1)}mm)`));
            statusEl.appendChild(sp);
        }

        this.buildModelTreeUI();
    }

    highlightComponent(object) {
        this.clearHighlight();
        if (!object) return;

        const box = new THREE.BoxHelper(object, 0x00e5ff);
        box.material.depthTest = false;
        box.material.transparent = true;
        box.material.opacity = 0.85;
        this.scene.add(box);
        this.highlightHelper = box;
        this.requestRender();
    }

    clearHighlight() {
        if (this.highlightHelper) {
            this.scene.remove(this.highlightHelper);
            if (this.highlightHelper.geometry) this.highlightHelper.geometry.dispose();
            if (this.highlightHelper.material) this.highlightHelper.material.dispose();
            this.highlightHelper = null;
            this.requestRender();
        }
    }

    isolateReset() {
        this.modelComponents.forEach(comp => {
            comp.visible = true;
            comp.object.visible = true;
        });
        if (this.edgeLines) {
            this.edgeLines.traverse(e => e.visible = true);
        }
        this.selectedComponentId = null;
        this.clearHighlight();
        const statusEl = document.getElementById('tree-status');
        if (statusEl) {
            statusEl.textContent = '';
            const sp = document.createElement('span');
            sp.textContent = '已恢复所有零部件显示';
            statusEl.appendChild(sp);
        }
        this.buildModelTreeUI();
        this.requestRender();
    }

    loadStoredPref(key) {
        try {
            return window.localStorage ? window.localStorage.getItem(key) : null;
        } catch (_) {
            return null;
        }
    }

    saveStoredPref(key, value) {
        try {
            if (window.localStorage) window.localStorage.setItem(key, value);
        } catch (_) { }
    }

    persistPrefs() {
        const theme = this.currentTheme || 'theme-dark';
        const lang = this.lang || 'zh';
        this.saveStoredPref('modelpeek_theme', theme);
        this.saveStoredPref('modelpeek_lang', lang);
        if (window.chrome && window.chrome.webview && typeof window.chrome.webview.postMessage === 'function') {
            try {
                window.chrome.webview.postMessage(`prefs:${theme}:${lang}`);
            } catch (_) { }
        }
    }

    initPreferences() {
        const validThemes = ['theme-dark', 'theme-blueprint', 'theme-studio', 'theme-grid'];
        const urlParams = new URLSearchParams(window.location.search);

        let theme = urlParams.get('theme') || this.loadStoredPref('modelpeek_theme') || 'theme-dark';
        if (!validThemes.includes(theme)) theme = 'theme-dark';

        let lang = urlParams.get('lang') || this.loadStoredPref('modelpeek_lang');
        if (!lang || !I18N[lang]) {
            const langs = (navigator.languages && navigator.languages.length) ? navigator.languages : [navigator.language || navigator.userLanguage || 'zh'];
            const hasZh = langs.some(l => String(l || '').toLowerCase().startsWith('zh'));
            lang = hasZh ? 'zh' : 'en';
        }

        this.setTheme(theme, false);
        this.setLanguage(lang, false);
    }

    setTheme(themeName, persist = true) {
        const validThemes = ['theme-dark', 'theme-blueprint', 'theme-studio', 'theme-grid'];
        if (!validThemes.includes(themeName)) themeName = 'theme-dark';
        this.currentTheme = themeName;
        document.body.classList.remove('theme-dark', 'theme-blueprint', 'theme-studio', 'theme-grid');
        document.body.classList.add(themeName);
        if (themeName === 'theme-studio') {
            if (this.gridHelper && this.gridHelper.material) this.gridHelper.material.color.setHex(0xaaaaaa);
            if (this.ambientLight) this.ambientLight.intensity = 0.9;
        } else if (themeName === 'theme-blueprint') {
            if (this.gridHelper && this.gridHelper.material) this.gridHelper.material.color.setHex(0x3a608d);
            if (this.ambientLight) this.ambientLight.intensity = 0.65;
        } else {
            if (this.gridHelper && this.gridHelper.material) this.gridHelper.material.color.setHex(0x444b58);
            if (this.ambientLight) this.ambientLight.intensity = 0.65;
        }

        const t = I18N[this.lang || 'zh'];
        const themeLabelMap = {
            'theme-dark': t.theme_dark,
            'theme-blueprint': t.theme_blueprint,
            'theme-studio': t.theme_studio,
            'theme-grid': t.theme_grid
        };
        const themeLabel = document.getElementById('theme-label');
        if (themeLabel && themeLabelMap[themeName]) {
            themeLabel.textContent = themeLabelMap[themeName];
        }
        document.querySelectorAll('.dropdown-option[data-theme-value]').forEach((opt) => {
            opt.classList.toggle('active', opt.dataset.themeValue === themeName);
        });

        this.applyDxfThemeColors();
        this.requestRender();
        if (persist) this.persistPrefs();
    }

    updateInfoPanel(stats) {
        document.getElementById('stat-name').innerText = stats.name;
        document.getElementById('stat-dims').innerText = (stats.sizeZ === null || stats.sizeZ === undefined)
            ? `${stats.sizeX} × ${stats.sizeY} mm`
            : `${stats.sizeX} × ${stats.sizeY} × ${stats.sizeZ} mm`;
        document.getElementById('stat-vertices').innerText = stats.vertices;
        document.getElementById('stat-faces').innerText = stats.faces;
    }

    buildDimensionAnnotations() {
        if (this.dimensionGroup) {
            this.scene.remove(this.dimensionGroup);
            this.dimensionGroup.traverse(child => {
                if (child.geometry) child.geometry.dispose();
                if (child.material) {
                    if (child.material.map) child.material.map.dispose();
                    child.material.dispose();
                }
            });
            this.dimensionGroup = null;
        }

        if (!this.showDimensions || !this.currentModel || !this.modelBBox) {
            this.requestRender();
            return;
        }

        const box = this.modelBBox;
        const min = box.min;
        const max = box.max;
        const size = new THREE.Vector3();
        box.getSize(size);
        if (size.x === 0 && size.y === 0 && size.z === 0) return;

        const group = new THREE.Group();
        const maxDim = Math.max(size.x, size.y, size.z);
        const offset = Math.max(maxDim * 0.08, 2);
        const tickLen = Math.max(maxDim * 0.03, 1);

        // 1. Subtle bounding box wireframe
        const boxGeom = new THREE.BoxGeometry(size.x, size.y, size.z);
        const boxCenter = new THREE.Vector3();
        box.getCenter(boxCenter);
        const wireMat = new THREE.MeshBasicMaterial({
            color: 0x00e5ff,
            wireframe: true,
            transparent: true,
            opacity: 0.35,
            depthTest: false
        });
        const wireMesh = new THREE.Mesh(boxGeom, wireMat);
        wireMesh.position.copy(boxCenter);
        group.add(wireMesh);

        // 2. Dimension lines & extension ticks (X, Y, Z)
        const lineMat = new THREE.LineBasicMaterial({
            color: 0x00e5ff,
            linewidth: 2,
            depthTest: false,
            transparent: true,
            opacity: 0.95
        });

        const linePositions = [];

        // --- X Dimension (Front Bottom) ---
        linePositions.push(
            min.x, min.y, max.z + offset,
            max.x, min.y, max.z + offset
        );
        linePositions.push(
            min.x, min.y, max.z,
            min.x, min.y, max.z + offset + tickLen,
            max.x, min.y, max.z,
            max.x, min.y, max.z + offset + tickLen
        );

        // --- Y Dimension (Front Left) ---
        linePositions.push(
            min.x - offset, min.y, max.z,
            min.x - offset, max.y, max.z
        );
        linePositions.push(
            min.x, min.y, max.z,
            min.x - offset - tickLen, min.y, max.z,
            min.x, max.y, max.z,
            min.x - offset - tickLen, max.y, max.z
        );

        const isFlat = size.z < Math.max(size.x, size.y, 1e-6) * 0.001;
        if (!isFlat) {
            // --- Z Dimension (Bottom Left) ---
            linePositions.push(
                min.x - offset, min.y, min.z,
                min.x - offset, min.y, max.z
            );
            linePositions.push(
                min.x, min.y, min.z,
                min.x - offset - tickLen, min.y, min.z,
                min.x, min.y, max.z,
                min.x - offset - tickLen, min.y, max.z
            );
        }

        const lineGeom = new THREE.BufferGeometry();
        lineGeom.setAttribute('position', new THREE.Float32BufferAttribute(linePositions, 3));
        const dimLines = new THREE.LineSegments(lineGeom, lineMat);
        dimLines.renderOrder = 998;
        group.add(dimLines);

        // 3. Text Sprites for X, Y (and Z for 3D models)
        const spriteScale = maxDim * 0.16;

        const labelX = this.createLabelSprite(`X: ${size.x.toFixed(1)} mm`, spriteScale);
        labelX.position.set(boxCenter.x, isFlat ? (min.y - offset) : min.y, isFlat ? max.z : (max.z + offset + tickLen * 1.5));
        group.add(labelX);

        const labelY = this.createLabelSprite(`Y: ${size.y.toFixed(1)} mm`, spriteScale);
        labelY.position.set(min.x - offset - tickLen * 1.5, boxCenter.y, max.z);
        group.add(labelY);

        if (!isFlat) {
            const labelZ = this.createLabelSprite(`Z: ${size.z.toFixed(1)} mm`, spriteScale);
            labelZ.position.set(min.x - offset - tickLen * 1.5, min.y, boxCenter.z);
            group.add(labelZ);
        }

        this.dimensionGroup = group;
        this.scene.add(this.dimensionGroup);
        this.requestRender();
    }

    createLabelSprite(text, scale) {
        const canvas = document.createElement('canvas');
        canvas.width = 512;
        canvas.height = 128;
        const ctx = canvas.getContext('2d');

        // Draw pill / rounded rect capsule
        ctx.fillStyle = 'rgba(15, 23, 42, 0.88)';
        ctx.strokeStyle = '#00e5ff';
        ctx.lineWidth = 6;

        const x = 8, y = 8, w = 496, h = 112, r = 24;
        ctx.beginPath();
        ctx.moveTo(x + r, y);
        ctx.arcTo(x + w, y, x + w, y + h, r);
        ctx.arcTo(x + w, y + h, x, y + h, r);
        ctx.arcTo(x, y + h, x, y, r);
        ctx.arcTo(x, y, x + w, y, r);
        ctx.closePath();
        ctx.fill();
        ctx.stroke();

        // Draw Text
        ctx.fillStyle = '#ffffff';
        ctx.font = 'bold 44px -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText(text, 256, 64);

        const texture = new THREE.CanvasTexture(canvas);
        texture.minFilter = THREE.LinearFilter;
        texture.wrapS = THREE.ClampToEdgeWrapping;
        texture.wrapT = THREE.ClampToEdgeWrapping;

        const mat = new THREE.SpriteMaterial({
            map: texture,
            depthTest: false,
            transparent: true
        });

        const sprite = new THREE.Sprite(mat);
        sprite.renderOrder = 999;
        sprite.scale.set(scale, scale * (128 / 512), 1);
        return sprite;
    }

    setLanguage(lang, persist = true) {
        if (!I18N[lang]) lang = 'zh';
        this.lang = lang;
        const t = I18N[lang];

        const setText = (id, text) => {
            const el = document.getElementById(id);
            if (el) el.innerText = text;
        };

        setText('btn-mode-shaded-edges', t.mode_shaded_edges);
        setText('btn-mode-shaded', t.mode_shaded);
        setText('btn-mode-wireframe', t.mode_wireframe);
        setText('btn-view-iso', t.view_iso);
        setText('btn-view-top', t.view_top);
        setText('btn-view-front', t.view_front);
        setText('btn-view-right', t.view_right);
        setText('btn-fit', t.fit);
        setText('btn-mode-2d-toggle', t.mode_2d);
        setText('btn-back-to-2d', t.mode_2d);
        setText('btn-fit-2d', t.fit_2d);
        setText('btn-rotate-2d', t.rotate_2d);
        setText('btn-dimensions', t.dimensions);
        setText('btn-measure', t.measure);
        setText('btn-section', t.section);

        const themeLabels = {
            'theme-dark': t.theme_dark,
            'theme-blueprint': t.theme_blueprint,
            'theme-studio': t.theme_studio,
            'theme-grid': t.theme_grid
        };
        document.querySelectorAll('.dropdown-option[data-theme-value]').forEach((opt) => {
            const v = opt.dataset.themeValue;
            if (themeLabels[v]) opt.textContent = themeLabels[v];
            opt.classList.toggle('active', v === (this.currentTheme || 'theme-dark'));
        });
        const themeLabelEl = document.getElementById('theme-label');
        if (themeLabelEl && themeLabels[this.currentTheme || 'theme-dark']) {
            themeLabelEl.textContent = themeLabels[this.currentTheme || 'theme-dark'];
        }

        const langLabelEl = document.getElementById('lang-label');
        if (langLabelEl) {
            langLabelEl.textContent = lang === 'zh' ? '🇨🇳 简中' : '🇺🇸 EN';
        }
        document.querySelectorAll('.dropdown-option[data-lang-value]').forEach((opt) => {
            opt.classList.toggle('active', opt.dataset.langValue === lang);
        });

        const measureTitle = document.querySelector('#measure-bar .tool-title');
        if (measureTitle) measureTitle.innerText = t.measure_title;
        setText('btn-measure-clear', t.measure_clear);
        setText('btn-measure-close', t.measure_close);

        const secTitle = document.querySelector('#section-bar .tool-title');
        if (secTitle) secTitle.innerText = t.section_title;
        setText('sec-invert', t.section_invert);
        setText('btn-section-close', t.section_close);

        const treeTitle = document.querySelector('.tree-title');
        if (treeTitle) treeTitle.innerText = t.tree_title;
        setText('btn-tree-isolate-reset', t.tree_all);
        const searchInput = document.getElementById('tree-search-input');
        if (searchInput) searchInput.placeholder = t.tree_search_placeholder;
        const treeStatus = document.getElementById('tree-status');
        if (treeStatus && !this.selectedComponentId) {
            treeStatus.textContent = '';
            const sp = document.createElement('span');
            sp.textContent = t.tree_status;
            treeStatus.appendChild(sp);
        }

        const statLabels = document.querySelectorAll('#info-panel .stat-label');
        if (statLabels.length >= 3) {
            statLabels[0].innerText = t.dims_label;
            statLabels[1].innerText = t.verts_label;
            statLabels[2].innerText = t.faces_label;
        }

        // Apply 2D/3D specific labels AFTER default 3D labels so 2D mode titles are preserved
        this.updateModeLabels();

        const loaderText = document.getElementById('loader-text');
        if (loaderText && (loaderText.innerText.includes('解析') || loaderText.innerText.includes('Loading'))) {
            loaderText.innerText = t.loading;
        }

        const statName = document.getElementById('stat-name');
        if (statName && (statName.innerText === '等待选择模型...' || statName.innerText === 'Select a 3D model to view...')) {
            statName.innerText = t.waiting;
        }

        if (persist) this.persistPrefs();
    }
}

// Instantiate on page load
window.addEventListener('DOMContentLoaded', () => {
    window.viewer = new ModelPeekViewer('canvas-container');
});
