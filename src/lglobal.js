// Leaflet as a global first, so the rotation plugin can find it
import L from 'leaflet';
globalThis.L = L;
export default L;
