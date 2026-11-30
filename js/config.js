// Frontend configuration. The API is served from the same origin as this page.
window.MAPX_CONFIG = {
  api: '/api/v1',
  // The public OpenStreetMap tile server has a usage policy (https://operations.osmfoundation.org/policies/tiles/).
  // For a busy public deployment, switch to a tile provider you are allowed to use at that volume.
  tileUrl: 'https://tile.openstreetmap.org/{z}/{x}/{y}.png',
  tileMaxZoom: 19,
  attribution: '&copy; <a href="https://www.openstreetmap.org/copyright" target="_blank" rel="noopener">OpenStreetMap</a> contributors'
};
