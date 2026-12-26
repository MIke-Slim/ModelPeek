/**
 * Enhanced Lightweight 2D/3D DXF Loader for Three.js
 * Supports: TABLES/LAYER (BYLAYER colors), BLOCKS/INSERT, DIMENSION,
 * LINE, CIRCLE, ARC, LWPOLYLINE (with bulge), POLYLINE/VERTEX (with bulge),
 * ELLIPSE, SPLINE, 3DFACE, SOLID, TEXT, and MTEXT (with DXF control sequences).
 */

(function () {
    const ACI_COLORS = {
        1: 0xff4d4f, // Red
        2: 0xfadb14, // Yellow
        3: 0x52c41a, // Green
        4: 0x00e5ff, // Cyan
        5: 0x4096ff, // Blue
        6: 0xff66e0, // Magenta
        7: 0xf0f4f8, // White (auto-inverted to dark ink in Studio White theme)
        8: 0x8c96a5, // Dark Gray
        9: 0xc5ccd6, // Light Gray
        10: 0xff0000, 11: 0xff7f7f, 12: 0xcc0000,
        20: 0xff3f00, 30: 0xff7f00, 40: 0xffbf00,
        50: 0xffff00, 60: 0xbfff00, 70: 0x7fff00,
        80: 0x3fff00, 90: 0x00ff00, 100: 0x00ff3f,
        110: 0x00ff7f, 120: 0x00ffbf, 130: 0x00ffff,
        140: 0x00bfff, 150: 0x007fff, 160: 0x003fff,
        170: 0x0000ff, 180: 0x3f00ff, 190: 0x7f00ff,
        200: 0xbf00ff, 210: 0xff00ff, 220: 0xff00bf,
        230: 0xff007f, 240: 0xff003f,
        250: 0x4a5568, 251: 0x64748b, 252: 0x94a3b8,
        253: 0xb0bac9, 254: 0xd0d7e2, 255: 0xeef2f7
    };

    const MAX_TEXT_LABELS = 600;
    const MAX_INSERT_DEPTH = 8;

    function getAciColor(index) {
        if (index === undefined || index === null || isNaN(index)) return 0x00e5ff;
        const idx = Math.abs(Math.round(index));
        if (idx === 0 || idx === 256) return 0xf0f4f8;
        if (ACI_COLORS[idx] !== undefined) return ACI_COLORS[idx];
        const r = Math.min(255, 80 + ((idx * 67) % 176));
        const g = Math.min(255, 80 + ((idx * 131) % 176));
        const b = Math.min(255, 80 + ((idx * 197) % 176));
        return (r << 16) | (g << 8) | b;
    }

    function decodeDxfText(raw) {
        if (!raw) return '';
        let s = String(raw);
        // Strip outer braces and inline MTEXT formatting commands
        s = s.replace(/\\P/g, '\n');
        s = s.replace(/\\p[^;]*;/g, '');
        s = s.replace(/\\~/g, ' ');
        s = s.replace(/~/g, ' ');
        s = s.replace(/\\S([^;^#]*)[\^#]([^;]*);/g, '$1/$2');
        s = s.replace(/\\[fFHCTQAW][^\s;\\{}]*;/g, '');
        s = s.replace(/\\[LlOoKk]/g, '');
        s = s.replace(/\\X/g, '\n');
        s = s.replace(/\\U\+([0-9A-Fa-f]{4})/g, function (_, hex) {
            return String.fromCharCode(parseInt(hex, 16));
        });
        s = s.replace(/%%[cC]/g, 'Ø');
        s = s.replace(/%%[dD]/g, '°');
        s = s.replace(/%%[pP]/g, '±');
        s = s.replace(/%%[uUoO]/g, '');
        s = s.replace(/%%%/g, '%');
        s = s.replace(/\\([{}])/g, '$1');
        s = s.replace(/[{}]/g, '');
        // Collapse accidental whitespace on each line
        return s.split('\n').map(function (ln) { return ln.trim(); }).filter(function (ln) { return ln.length > 0; }).join('\n');
    }

    function identityMatrix() {
        return [
            1, 0, 0, 0,
            0, 1, 0, 0,
            0, 0, 1, 0,
            0, 0, 0, 1
        ];
    }

    // Column-major 4x4 multiply a * b
    function mulMat4(a, b) {
        const out = new Array(16);
        for (let r = 0; r < 4; r++) {
            for (let c = 0; c < 4; c++) {
                out[c * 4 + r] =
                    a[0 * 4 + r] * b[c * 4 + 0] +
                    a[1 * 4 + r] * b[c * 4 + 1] +
                    a[2 * 4 + r] * b[c * 4 + 2] +
                    a[3 * 4 + r] * b[c * 4 + 3];
            }
        }
        return out;
    }

    function makeInsertMatrix(tx, ty, tz, sx, sy, sz, rotDeg, bx, by, bz) {
        const rad = (rotDeg || 0) * Math.PI / 180;
        const c = Math.cos(rad), s = Math.sin(rad);
        const mTrans = [1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  tx, ty, tz, 1];
        const mRot   = [c, s, 0, 0, -s, c, 0, 0,  0, 0, 1, 0,  0, 0, 0, 1];
        const mScale = [sx, 0, 0, 0,  0, sy, 0, 0,  0, 0, sz, 0,  0, 0, 0, 1];
        const mBase  = [1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  -bx, -by, -bz, 1];
        return mulMat4(mulMat4(mulMat4(mTrans, mRot), mScale), mBase);
    }

    function xformPt(m, x, y, z) {
        return {
            x: m[0] * x + m[4] * y + m[8]  * z + m[12],
            y: m[1] * x + m[5] * y + m[9]  * z + m[13],
            z: m[2] * x + m[6] * y + m[10] * z + m[14]
        };
    }

    function interpolateBulge(p1, p2, bulge, outPts) {
        if (!bulge || Math.abs(bulge) < 1e-6) {
            outPts.push(p1, p2);
            return;
        }
        const dx = p2.x - p1.x;
        const dy = p2.y - p1.y;
        const chord = Math.hypot(dx, dy);
        if (chord < 1e-6) {
            outPts.push(p1, p2);
            return;
        }
        const theta = 4 * Math.atan(bulge); // included angle (signed)
        const sinHalf = Math.sin(theta / 2);
        if (Math.abs(sinHalf) < 1e-6) {
            outPts.push(p1, p2);
            return;
        }
        const radius = Math.abs(chord / (2 * sinHalf));
        const mx = (p1.x + p2.x) * 0.5;
        const my = (p1.y + p2.y) * 0.5;
        const nx = -dy / chord;
        const ny = dx / chord;
        const d = (chord * (1 - bulge * bulge)) / (4 * bulge);
        const cx = mx + nx * d;
        const cy = my + ny * d;
        const startAng = Math.atan2(p1.y - cy, p1.x - cx);
        const segs = Math.max(8, Math.min(48, Math.ceil(Math.abs(theta) / (Math.PI / 16))));
        const z1 = p1.z || 0;
        const z2 = p2.z || 0;
        let prev = { x: p1.x, y: p1.y, z: z1 };
        for (let s = 1; s <= segs; s++) {
            const t = s / segs;
            const ang = startAng + theta * t;
            const cur = {
                x: cx + Math.cos(ang) * radius,
                y: cy + Math.sin(ang) * radius,
                z: z1 + (z2 - z1) * t
            };
            outPts.push(prev, cur);
            prev = cur;
        }
    }

    function createTextLabelMesh(text, pos, height, rotDeg, colorHex, hAlign, vAlign, mtextAttach, layerName) {
        if (typeof document === 'undefined') return null;
        const lines = text.split('\n');
        const fontPx = 42;
        const lineH = Math.round(fontPx * 1.24);
        const fontSpec = `${fontPx}px "Microsoft YaHei", "Segoe UI", "PingFang SC", Arial, sans-serif`;

        const canvas = document.createElement('canvas');
        const ctx = canvas.getContext('2d');
        ctx.font = fontSpec;
        let maxW = 16;
        for (let i = 0; i < lines.length; i++) {
            const w = ctx.measureText(lines[i]).width;
            if (w > maxW) maxW = w;
        }
        const padX = 12;
        const padY = 8;
        canvas.width = Math.min(2048, Math.max(32, Math.ceil(maxW + padX * 2)));
        canvas.height = Math.min(1024, Math.max(32, Math.ceil(lines.length * lineH + padY * 2)));

        ctx.clearRect(0, 0, canvas.width, canvas.height);
        ctx.font = fontSpec;
        ctx.textBaseline = 'top';
        ctx.textAlign = 'left';
        const cssColor = '#' + colorHex.toString(16).padStart(6, '0');
        ctx.fillStyle = cssColor;
        for (let i = 0; i < lines.length; i++) {
            ctx.fillText(lines[i], padX, padY + i * lineH);
        }

        const texture = new THREE.CanvasTexture(canvas);
        texture.minFilter = THREE.LinearFilter;
        texture.magFilter = THREE.LinearFilter;
        texture.generateMipmaps = false;

        const worldH = Math.max((height || 2.5) * (lines.length * 1.24 + (padY * 2) / fontPx), 0.1);
        const worldW = worldH * (canvas.width / canvas.height);

        const geom = new THREE.PlaneGeometry(worldW, worldH);
        const mat = new THREE.MeshBasicMaterial({
            map: texture,
            transparent: true,
            depthWrite: false,
            side: THREE.DoubleSide
        });
        const mesh = new THREE.Mesh(geom, mat);

        // Compute anchor offset in local unrotated label coordinates
        let ox = worldW * 0.5; // default left
        let oy = worldH * 0.5; // default bottom
        if (mtextAttach && mtextAttach >= 1 && mtextAttach <= 9) {
            const col = (mtextAttach - 1) % 3; // 0=left, 1=center, 2=right
            const row = Math.floor((mtextAttach - 1) / 3); // 0=top, 1=mid, 2=bottom
            ox = col === 0 ? worldW * 0.5 : (col === 1 ? 0 : -worldW * 0.5);
            oy = row === 0 ? -worldH * 0.5 : (row === 1 ? 0 : worldH * 0.5);
        } else {
            if (hAlign === 1 || hAlign === 4) ox = 0;
            else if (hAlign === 2) ox = -worldW * 0.5;
            if (vAlign === 2) oy = 0;
            else if (vAlign === 3) oy = -worldH * 0.5;
        }

        const rad = (rotDeg || 0) * Math.PI / 180;
        const c = Math.cos(rad), s = Math.sin(rad);
        mesh.position.set(
            pos.x + (ox * c - oy * s),
            pos.y + (ox * s + oy * c),
            (pos.z || 0) + 0.01
        );
        mesh.rotation.z = rad;
        mesh.userData.isTextLabel = true;
        mesh.userData.skipModelTree = true;
        mesh.userData.dxfLayer = layerName;
        mesh.userData.dxfOrigColor = colorHex;
        mesh.userData.textContent = text;
        mesh.userData.textCanvas = canvas;
        mesh.userData.textLines = lines;
        mesh.userData.textFontSpec = fontSpec;
        mesh.userData.textLineH = lineH;
        mesh.userData.textPadX = padX;
        mesh.userData.textPadY = padY;
        return mesh;
    }

    function parsePairs(text) {
        const lines = text.split(/\r\n|\r|\n/);
        const pairs = [];
        for (let i = 0; i + 1 < lines.length; i += 2) {
            const code = parseInt(lines[i].trim(), 10);
            if (isNaN(code)) continue;
            pairs.push(code, lines[i + 1].trim());
        }
        return pairs;
    }

    function newEntity(type) {
        return {
            type: type,
            layer: '0',
            color: undefined,
            flag: 0,
            points: [],
            fitPoints: [],
            ctrlPoints: [],
            elevation: 0,
            bulge: 0,
            scaleX: 1,
            scaleY: 1,
            scaleZ: 1,
            rotation: 0,
            height: 2.5,
            hAlign: 0,
            vAlign: 0,
            attach: 0,
            text: ''
        };
    }

    function applyPairToEntity(ent, code, val) {
        switch (code) {
            case 1:
                ent.text = (ent.text || '') + val;
                break;
            case 2:
                ent.name = val;
                break;
            case 3:
                if (ent.type === 'MTEXT') ent.text = (ent.text || '') + val;
                break;
            case 8:
                ent.layer = val || '0';
                break;
            case 62:
                ent.color = parseInt(val, 10);
                break;
            case 70:
                ent.flag = parseInt(val, 10);
                break;
            case 71:
                ent.attach = parseInt(val, 10);
                break;
            case 72:
                ent.hAlign = parseInt(val, 10);
                break;
            case 73:
                ent.vAlign = parseInt(val, 10);
                break;
            case 38:
                ent.elevation = parseFloat(val) || 0;
                break;
            case 40:
                ent.radius = parseFloat(val);
                ent.height = parseFloat(val);
                ent.ratio = parseFloat(val);
                break;
            case 41:
                ent.scaleX = parseFloat(val);
                ent.startParam = parseFloat(val);
                break;
            case 42:
                if (ent.type === 'LWPOLYLINE' && ent.points.length > 0) {
                    ent.points[ent.points.length - 1].bulge = parseFloat(val) || 0;
                } else {
                    ent.bulge = parseFloat(val) || 0;
                    ent.scaleY = parseFloat(val);
                    ent.endParam = parseFloat(val);
                }
                break;
            case 43:
                ent.scaleZ = parseFloat(val);
                break;
            case 50:
                ent.startAngle = parseFloat(val);
                ent.rotation = parseFloat(val);
                break;
            case 51:
                ent.endAngle = parseFloat(val);
                break;
            case 10: {
                const n = parseFloat(val) || 0;
                if (ent.type === 'LWPOLYLINE') {
                    ent.points.push({ x: n, y: 0, z: ent.elevation || 0, bulge: 0 });
                } else if (ent.type === 'SPLINE') {
                    ent.ctrlPoints.push({ x: n, y: 0, z: 0 });
                } else {
                    ent.x1 = n; ent.cx = n;
                }
                break;
            }
            case 20: {
                const n = parseFloat(val) || 0;
                if (ent.type === 'LWPOLYLINE' && ent.points.length > 0) {
                    ent.points[ent.points.length - 1].y = n;
                } else if (ent.type === 'SPLINE' && ent.ctrlPoints.length > 0) {
                    ent.ctrlPoints[ent.ctrlPoints.length - 1].y = n;
                } else {
                    ent.y1 = n; ent.cy = n;
                }
                break;
            }
            case 30: {
                const n = parseFloat(val) || 0;
                if (ent.type === 'LWPOLYLINE' && ent.points.length > 0) {
                    ent.points[ent.points.length - 1].z = n;
                } else if (ent.type === 'SPLINE' && ent.ctrlPoints.length > 0) {
                    ent.ctrlPoints[ent.ctrlPoints.length - 1].z = n;
                } else {
                    ent.z1 = n; ent.cz = n;
                }
                break;
            }
            case 11: {
                const n = parseFloat(val) || 0;
                if (ent.type === 'SPLINE') {
                    ent.fitPoints.push({ x: n, y: 0, z: 0 });
                } else {
                    ent.x2 = n;
                    ent.hasAlignPt = true;
                }
                break;
            }
            case 21: {
                const n = parseFloat(val) || 0;
                if (ent.type === 'SPLINE' && ent.fitPoints.length > 0) {
                    ent.fitPoints[ent.fitPoints.length - 1].y = n;
                } else {
                    ent.y2 = n;
                }
                break;
            }
            case 31: {
                const n = parseFloat(val) || 0;
                if (ent.type === 'SPLINE' && ent.fitPoints.length > 0) {
                    ent.fitPoints[ent.fitPoints.length - 1].z = n;
                } else {
                    ent.z2 = n;
                }
                break;
            }
            case 12: ent.x3 = parseFloat(val) || 0; break;
            case 22: ent.y3 = parseFloat(val) || 0; break;
            case 32: ent.z3 = parseFloat(val) || 0; break;
            case 13: ent.x4 = parseFloat(val) || 0; break;
            case 23: ent.y4 = parseFloat(val) || 0; break;
            case 33: ent.z4 = parseFloat(val) || 0; break;
            case 14: ent.x5 = parseFloat(val) || 0; break;
            case 24: ent.y5 = parseFloat(val) || 0; break;
            case 34: ent.z5 = parseFloat(val) || 0; break;
        }
    }

    function pushPolylineVertices(entList, destArray) {
        let curPoly = null;
        for (let i = 0; i < entList.length; i++) {
            const e = entList[i];
            if (e.type === 'POLYLINE') {
                curPoly = {
                    type: 'LWPOLYLINE',
                    layer: e.layer,
                    color: e.color,
                    flag: e.flag,
                    elevation: e.z1 || 0,
                    points: []
                };
            } else if (e.type === 'VERTEX' && curPoly) {
                curPoly.points.push({
                    x: e.x1 || 0,
                    y: e.y1 || 0,
                    z: (e.z1 !== undefined ? e.z1 : curPoly.elevation) || 0,
                    bulge: e.bulge || 0
                });
            } else if (e.type === 'SEQEND' && curPoly) {
                if (curPoly.points.length >= 2) destArray.push(curPoly);
                curPoly = null;
            } else if (!curPoly) {
                destArray.push(e);
            }
        }
        if (curPoly && curPoly.points.length >= 2) destArray.push(curPoly);
    }

    class DXFLoader extends THREE.Loader {
        constructor(manager) {
            super(manager);
        }

        load(url, onLoad, onProgress, onError) {
            const scope = this;
            const loader = new THREE.FileLoader(scope.manager);
            loader.setPath(scope.path);
            loader.setResponseType('text');
            loader.setRequestHeader(scope.requestHeader);
            loader.setWithCredentials(scope.withCredentials);
            loader.load(url, function (text) {
                try {
                    onLoad(scope.parse(text));
                } catch (e) {
                    if (onError) onError(e);
                    else console.error(e);
                    scope.manager.itemError(url);
                }
            }, onProgress, onError);
        }

        parse(text) {
            const pairs = parsePairs(text);
            const layers = {}; // layerName -> { color: int, off: bool }
            const blocks = {}; // blockName -> { base: {x,y,z}, entities: [] }
            const rawEntities = [];

            let section = '';
            let inLayerTable = false;
            let curLayer = null;
            let curBlock = null;
            let curEntity = null;

            function finishCurEntity() {
                if (!curEntity) return;
                if (section === 'BLOCKS' && curBlock) {
                    curBlock.entities.push(curEntity);
                } else if (section === 'ENTITIES') {
                    rawEntities.push(curEntity);
                }
                curEntity = null;
            }

            for (let i = 0; i < pairs.length; i += 2) {
                const code = pairs[i];
                const val = pairs[i + 1];

                if (code === 0) {
                    if (val === 'SECTION') {
                        finishCurEntity();
                        section = '';
                        inLayerTable = false;
                        curLayer = null;
                        curBlock = null;
                        continue;
                    }
                    if (val === 'ENDSEC') {
                        finishCurEntity();
                        section = '';
                        inLayerTable = false;
                        curLayer = null;
                        curBlock = null;
                        continue;
                    }
                    if (section === 'TABLES') {
                        if (val === 'LAYER' && inLayerTable) {
                            curLayer = { name: '', color: 7, off: false };
                            continue;
                        }
                        if (val === 'ENDTAB') {
                            inLayerTable = false;
                            curLayer = null;
                            continue;
                        }
                    } else if (section === 'BLOCKS') {
                        if (val === 'BLOCK') {
                            finishCurEntity();
                            curBlock = { name: '', bx: 0, by: 0, bz: 0, entities: [], headerDone: false };
                            continue;
                        }
                        if (val === 'ENDBLK') {
                            finishCurEntity();
                            if (curBlock && curBlock.name) {
                                const merged = [];
                                pushPolylineVertices(curBlock.entities, merged);
                                blocks[curBlock.name] = {
                                    bx: curBlock.bx,
                                    by: curBlock.by,
                                    bz: curBlock.bz,
                                    entities: merged
                                };
                            }
                            curBlock = null;
                            continue;
                        }
                        if (curBlock) {
                            finishCurEntity();
                            curBlock.headerDone = true;
                            curEntity = newEntity(val);
                            continue;
                        }
                    } else if (section === 'ENTITIES') {
                        finishCurEntity();
                        curEntity = newEntity(val);
                        continue;
                    }
                } else if (code === 2 && !section) {
                    section = val.toUpperCase();
                    continue;
                } else if (section === 'TABLES') {
                    if (code === 2 && val.toUpperCase() === 'LAYER' && !curLayer) {
                        inLayerTable = true;
                    } else if (inLayerTable && curLayer) {
                        if (code === 2) {
                            curLayer.name = val;
                            layers[val] = curLayer;
                        } else if (code === 62) {
                            const c = parseInt(val, 10);
                            if (!isNaN(c)) {
                                curLayer.off = c < 0;
                                curLayer.color = Math.abs(c);
                            }
                        }
                    }
                } else if (section === 'BLOCKS' && curBlock && !curEntity) {
                    if (code === 2) curBlock.name = val;
                    else if (code === 10) curBlock.bx = parseFloat(val) || 0;
                    else if (code === 20) curBlock.by = parseFloat(val) || 0;
                    else if (code === 30) curBlock.bz = parseFloat(val) || 0;
                } else if (curEntity) {
                    applyPairToEntity(curEntity, code, val);
                }
            }
            finishCurEntity();

            const entities = [];
            pushPolylineVertices(rawEntities, entities);

            // Geometry buckets
            const layerBuckets = {}; // layerName -> { positions: [], colors: [] }
            const meshPositions = [];
            const meshColors = [];
            const textLabels = [];
            let textCount = 0;

            function resolveColor(ent, parentColorHex) {
                if (ent.color !== undefined && !isNaN(ent.color) && ent.color !== 256) {
                    if (ent.color === 0) return parentColorHex !== undefined ? parentColorHex : 0xf0f4f8;
                    return getAciColor(ent.color);
                }
                const lyr = layers[ent.layer];
                if (lyr && lyr.color) return getAciColor(lyr.color);
                return parentColorHex !== undefined ? parentColorHex : 0x00e5ff;
            }

            function getBucket(layerName) {
                const key = layerName || '0';
                if (!layerBuckets[key]) layerBuckets[key] = { positions: [], colors: [] };
                return layerBuckets[key];
            }

            function addSeg(bucket, m, x1, y1, z1, x2, y2, z2, r, g, b) {
                const p1 = xformPt(m, x1, y1, z1);
                const p2 = xformPt(m, x2, y2, z2);
                bucket.positions.push(p1.x, p1.y, p1.z, p2.x, p2.y, p2.z);
                bucket.colors.push(r, g, b, r, g, b);
            }

            function emitEntity(ent, mat, parentLayer, parentColorHex, depth) {
                const layerName = (ent.layer === '0' && parentLayer) ? parentLayer : (ent.layer || '0');
                const colHex = resolveColor(ent, parentColorHex);
                const r = ((colHex >> 16) & 255) / 255;
                const g = ((colHex >> 8) & 255) / 255;
                const b = (colHex & 255) / 255;
                const bucket = getBucket(layerName);

                switch (ent.type) {
                    case 'LINE': {
                        addSeg(bucket, mat,
                            ent.x1 || 0, ent.y1 || 0, ent.z1 || 0,
                            ent.x2 || 0, ent.y2 || 0, ent.z2 || 0,
                            r, g, b);
                        break;
                    }
                    case 'CIRCLE': {
                        const cx = ent.cx || 0, cy = ent.cy || 0, cz = ent.cz || 0;
                        const rad = ent.radius || 0;
                        if (rad > 0) {
                            const segs = 48;
                            for (let s = 0; s < segs; s++) {
                                const th1 = (s / segs) * Math.PI * 2;
                                const th2 = ((s + 1) / segs) * Math.PI * 2;
                                addSeg(bucket, mat,
                                    cx + Math.cos(th1) * rad, cy + Math.sin(th1) * rad, cz,
                                    cx + Math.cos(th2) * rad, cy + Math.sin(th2) * rad, cz,
                                    r, g, b);
                            }
                        }
                        break;
                    }
                    case 'ARC': {
                        const cx = ent.cx || 0, cy = ent.cy || 0, cz = ent.cz || 0;
                        const rad = ent.radius || 0;
                        let aStart = ((ent.startAngle || 0) * Math.PI) / 180;
                        let aEnd = ((ent.endAngle !== undefined ? ent.endAngle : 360) * Math.PI) / 180;
                        if (aEnd <= aStart) aEnd += Math.PI * 2;
                        if (rad > 0) {
                            const segs = 32;
                            for (let s = 0; s < segs; s++) {
                                const th1 = aStart + (s / segs) * (aEnd - aStart);
                                const th2 = aStart + ((s + 1) / segs) * (aEnd - aStart);
                                addSeg(bucket, mat,
                                    cx + Math.cos(th1) * rad, cy + Math.sin(th1) * rad, cz,
                                    cx + Math.cos(th2) * rad, cy + Math.sin(th2) * rad, cz,
                                    r, g, b);
                            }
                        }
                        break;
                    }
                    case 'LWPOLYLINE': {
                        const pts = ent.points || [];
                        const isClosed = (ent.flag & 1) === 1;
                        const segPts = [];
                        for (let p = 0; p < pts.length - 1; p++) {
                            interpolateBulge(pts[p], pts[p + 1], pts[p].bulge || 0, segPts);
                        }
                        if (isClosed && pts.length > 2) {
                            interpolateBulge(pts[pts.length - 1], pts[0], pts[pts.length - 1].bulge || 0, segPts);
                        }
                        for (let k = 0; k + 1 < segPts.length; k += 2) {
                            addSeg(bucket, mat,
                                segPts[k].x, segPts[k].y, segPts[k].z || 0,
                                segPts[k + 1].x, segPts[k + 1].y, segPts[k + 1].z || 0,
                                r, g, b);
                        }
                        break;
                    }
                    case 'ELLIPSE': {
                        const cx = ent.cx || 0, cy = ent.cy || 0, cz = ent.cz || 0;
                        const mx = ent.x2 || 1, my = ent.y2 || 0, mz = ent.z2 || 0;
                        const ratio = (ent.ratio !== undefined && !isNaN(ent.ratio) && ent.ratio > 0) ? ent.ratio : 1;
                        const majorLen = Math.hypot(mx, my, mz) || 1;
                        // Minor axis perpendicular to major axis in XY plane
                        const nx = -my / majorLen * majorLen * ratio;
                        const ny =  mx / majorLen * majorLen * ratio;
                        const nz = 0;
                        const tStart = (ent.startParam !== undefined && !isNaN(ent.startParam)) ? ent.startParam : 0;
                        let tEnd = (ent.endParam !== undefined && !isNaN(ent.endParam)) ? ent.endParam : Math.PI * 2;
                        if (tEnd <= tStart) tEnd += Math.PI * 2;
                        const segs = 48;
                        let px = cx + mx * Math.cos(tStart) + nx * Math.sin(tStart);
                        let py = cy + my * Math.cos(tStart) + ny * Math.sin(tStart);
                        let pz = cz + mz * Math.cos(tStart) + nz * Math.sin(tStart);
                        for (let s = 1; s <= segs; s++) {
                            const t = tStart + (s / segs) * (tEnd - tStart);
                            const qx = cx + mx * Math.cos(t) + nx * Math.sin(t);
                            const qy = cy + my * Math.cos(t) + ny * Math.sin(t);
                            const qz = cz + mz * Math.cos(t) + nz * Math.sin(t);
                            addSeg(bucket, mat, px, py, pz, qx, qy, qz, r, g, b);
                            px = qx; py = qy; pz = qz;
                        }
                        break;
                    }
                    case 'SPLINE': {
                        const pts = ent.fitPoints.length >= 2 ? ent.fitPoints : ent.ctrlPoints;
                        if (pts.length >= 2) {
                            for (let p = 0; p < pts.length - 1; p++) {
                                addSeg(bucket, mat,
                                    pts[p].x, pts[p].y, pts[p].z || 0,
                                    pts[p + 1].x, pts[p + 1].y, pts[p + 1].z || 0,
                                    r, g, b);
                            }
                            if ((ent.flag & 1) === 1 && pts.length > 2) {
                                const a = pts[pts.length - 1], c = pts[0];
                                addSeg(bucket, mat, a.x, a.y, a.z || 0, c.x, c.y, c.z || 0, r, g, b);
                            }
                        }
                        break;
                    }
                    case '3DFACE':
                    case 'SOLID': {
                        const p1 = xformPt(mat, ent.x1 || 0, ent.y1 || 0, ent.z1 || 0);
                        const p2 = xformPt(mat, ent.x2 || 0, ent.y2 || 0, ent.z2 || 0);
                        const p3 = xformPt(mat, ent.x3 || 0, ent.y3 || 0, ent.z3 || 0);
                        const has4 = (ent.x4 !== undefined || ent.y4 !== undefined || ent.z4 !== undefined);
                        const p4 = has4 ? xformPt(mat, ent.x4 || 0, ent.y4 || 0, ent.z4 || 0) : p3;

                        if (ent.type === 'SOLID') {
                            // DXF SOLID order is p1, p2, p4, p3
                            meshPositions.push(p1.x, p1.y, p1.z, p2.x, p2.y, p2.z, p3.x, p3.y, p3.z);
                            meshColors.push(r, g, b, r, g, b, r, g, b);
                            if (p4.x !== p3.x || p4.y !== p3.y || p4.z !== p3.z) {
                                meshPositions.push(p2.x, p2.y, p2.z, p4.x, p4.y, p4.z, p3.x, p3.y, p3.z);
                                meshColors.push(r, g, b, r, g, b, r, g, b);
                            }
                        } else {
                            meshPositions.push(p1.x, p1.y, p1.z, p2.x, p2.y, p2.z, p3.x, p3.y, p3.z);
                            meshColors.push(r, g, b, r, g, b, r, g, b);
                            if (p4.x !== p3.x || p4.y !== p3.y || p4.z !== p3.z) {
                                meshPositions.push(p1.x, p1.y, p1.z, p3.x, p3.y, p3.z, p4.x, p4.y, p4.z);
                                meshColors.push(r, g, b, r, g, b, r, g, b);
                            }
                        }
                        break;
                    }
                    case 'INSERT': {
                        if (depth >= MAX_INSERT_DEPTH) break;
                        const blk = blocks[ent.name];
                        if (!blk) break;
                        const sx = (ent.scaleX !== undefined && !isNaN(ent.scaleX) && ent.scaleX !== 0) ? ent.scaleX : 1;
                        const sy = (ent.scaleY !== undefined && !isNaN(ent.scaleY) && ent.scaleY !== 0) ? ent.scaleY : 1;
                        const sz = (ent.scaleZ !== undefined && !isNaN(ent.scaleZ) && ent.scaleZ !== 0) ? ent.scaleZ : 1;
                        const localMat = makeInsertMatrix(
                            ent.x1 || 0, ent.y1 || 0, ent.z1 || 0,
                            sx, sy, sz, ent.rotation || 0,
                            blk.bx, blk.by, blk.bz
                        );
                        const childMat = mulMat4(mat, localMat);
                        for (let k = 0; k < blk.entities.length; k++) {
                            emitEntity(blk.entities[k], childMat, layerName, colHex, depth + 1);
                        }
                        break;
                    }
                    case 'DIMENSION': {
                        if (depth >= MAX_INSERT_DEPTH) break;
                        const blk = ent.name ? blocks[ent.name] : null;
                        if (blk && blk.entities.length > 0) {
                            // Anonymous *D blocks already hold exact geometry & text in world coords
                            for (let k = 0; k < blk.entities.length; k++) {
                                emitEntity(blk.entities[k], mat, layerName, colHex, depth + 1);
                            }
                        } else if (ent.x4 !== undefined && ent.x5 !== undefined) {
                            addSeg(bucket, mat, ent.x4, ent.y4 || 0, ent.z4 || 0, ent.x1 || 0, ent.y1 || 0, ent.z1 || 0, r, g, b);
                            addSeg(bucket, mat, ent.x1 || 0, ent.y1 || 0, ent.z1 || 0, ent.x5, ent.y5 || 0, ent.z5 || 0, r, g, b);
                        }
                        break;
                    }
                    case 'TEXT':
                    case 'MTEXT': {
                        if (textCount >= MAX_TEXT_LABELS) break;
                        const clean = decodeDxfText(ent.text);
                        if (!clean) break;
                        let anchorX = ent.x1 || 0;
                        let anchorY = ent.y1 || 0;
                        let anchorZ = ent.z1 || 0;
                        if (ent.type === 'TEXT' && (ent.hAlign || ent.vAlign) && ent.hasAlignPt) {
                            if ((ent.x2 || 0) !== 0 || (ent.y2 || 0) !== 0) {
                                anchorX = ent.x2 || 0;
                                anchorY = ent.y2 || 0;
                                anchorZ = ent.z2 || anchorZ;
                            }
                        }
                        let rot = ent.rotation || 0;
                        if (ent.type === 'MTEXT' && ent.hasAlignPt && (ent.x2 || ent.y2)) {
                            rot = Math.atan2(ent.y2 || 0, ent.x2 || 0) * 180 / Math.PI;
                        }
                        const worldPos = xformPt(mat, anchorX, anchorY, anchorZ);
                        // Scale rotation & height roughly by insert matrix X/Y basis length
                        const basisXLen = Math.hypot(mat[0], mat[1]) || 1;
                        const basisAng = Math.atan2(mat[1], mat[0]) * 180 / Math.PI;
                        const lbl = createTextLabelMesh(
                            clean, worldPos, (ent.height || 2.5) * basisXLen, rot + basisAng,
                            colHex, ent.hAlign, ent.vAlign,
                            ent.type === 'MTEXT' ? (ent.attach || 1) : 0,
                            layerName
                        );
                        if (lbl) {
                            textLabels.push(lbl);
                            textCount++;
                        } else {
                            // Node headless parser check fallback metadata
                            textLabels.push({ userData: { isTextLabel: true, textContent: clean, dxfLayer: layerName } });
                            textCount++;
                        }
                        break;
                    }
                }
            }

            const idMat = identityMatrix();
            for (let i = 0; i < entities.length; i++) {
                emitEntity(entities[i], idMat, null, undefined, 0);
            }

            const group = new THREE.Group();
            group.name = 'DXF Model';
            group.userData.isDXF = true;
            group.userData.layers = layers;
            group.userData.blockCount = Object.keys(blocks).length;
            group.userData.textCount = textCount;

            // 1. Emit one LineSegments per layer for clean layer toggle in the tree
            const layerNames = Object.keys(layerBuckets);
            for (let i = 0; i < layerNames.length; i++) {
                const name = layerNames[i];
                const bkt = layerBuckets[name];
                if (bkt.positions.length === 0) continue;
                const lineGeom = new THREE.BufferGeometry();
                lineGeom.setAttribute('position', new THREE.Float32BufferAttribute(bkt.positions, 3));
                const colorArr = new Float32Array(bkt.colors);
                lineGeom.setAttribute('color', new THREE.BufferAttribute(colorArr, 3));
                const lineMat = new THREE.LineBasicMaterial({ vertexColors: true, linewidth: 1.5 });
                const linesMesh = new THREE.LineSegments(lineGeom, lineMat);
                linesMesh.name = name;
                linesMesh.userData.isDxfLines = true;
                linesMesh.userData.dxfLayer = name;
                linesMesh.userData.origColors = new Float32Array(colorArr);
                if (layers[name] && layers[name].off) {
                    linesMesh.visible = false;
                }
                group.add(linesMesh);
            }

            // 2. Emit 3DFACE / SOLID mesh geometry
            if (meshPositions.length > 0) {
                const meshGeom = new THREE.BufferGeometry();
                meshGeom.setAttribute('position', new THREE.Float32BufferAttribute(meshPositions, 3));
                meshGeom.setAttribute('color', new THREE.Float32BufferAttribute(meshColors, 3));
                meshGeom.computeVertexNormals();
                const meshMat = new THREE.MeshStandardMaterial({
                    vertexColors: true,
                    side: THREE.DoubleSide,
                    roughness: 0.4,
                    metalness: 0.1
                });
                const facesMesh = new THREE.Mesh(meshGeom, meshMat);
                facesMesh.name = 'DXF 三维实体面';
                group.add(facesMesh);
            }

            // 3. Emit single toggleable text & annotations group
            if (textLabels.length > 0) {
                const textGroup = new THREE.Group();
                textGroup.name = 'DXF 文字与标注';
                textGroup.userData.isTextGroup = true;
                for (let i = 0; i < textLabels.length; i++) {
                    if (textLabels[i].isObject3D) {
                        textGroup.add(textLabels[i]);
                    }
                }
                group.add(textGroup);
            }

            return group;
        }
    }

    DXFLoader.decodeDxfText = decodeDxfText;
    THREE.DXFLoader = DXFLoader;
})();
