// kml.js - KML Studio: drawing, routing, import and export of routes.

        // --- Map Initialization ---
        const map = L.map('map', {
            zoomControl: false
        }).setView([48.8566, 2.3522], 5); // Centered over Europe (Paris coordinates) default

        // Moved zoom controls to bottom-left since the panel is now on the right
        L.control.zoom({ position: 'bottomleft' }).addTo(map);

        // --- Layers ---
        // Using Google Maps (Standard) to match the exact color palette requested (mint green/light blue)
        const streetLayer = L.tileLayer('https://mt1.google.com/vt/lyrs=m&x={x}&y={y}&z={z}', {
            attribution: '&copy; Google Maps',
            maxZoom: 20
        });

        // Satellite Layer (Google Maps Hybrid - Satellite with borders and labels)
        const satelliteLayer = L.tileLayer('https://mt1.google.com/vt/lyrs=y&x={x}&y={y}&z={z}', {
            attribution: '&copy; Google Maps',
            maxZoom: 20
        });

        streetLayer.addTo(map);
        let isSatellite = false;

        // --- App State ---
        let routePoints = []; 
        let markers = []; 
        let mainPolyline = L.polyline([], { color: '#3b82f6', weight: 5, opacity: 0.8, lineJoin: 'round' }).addTo(map);
        let mode = 'draw'; 

        // Custom marker icon
        const dotIcon = L.divIcon({
            className: 'custom-div-icon',
            html: `<div style="background-color: #3b82f6; width: 12px; height: 12px; border-radius: 50%; border: 2px solid #0f172a; box-shadow: 0 0 4px rgba(0,0,0,0.8);"></div>`,
            iconSize: [12, 12],
            iconAnchor: [6, 6]
        });

        // --- Map Events (Draw) ---
        map.on('click', function(e) {
            if (mode !== 'draw') return;
            const latlng = e.latlng;
            addPointToRoute(latlng);
        });

        function addPointToRoute(latlng) {
            routePoints.push(latlng);
            const marker = L.marker(latlng, { icon: dotIcon, interactive: false }).addTo(map);
            markers.push(marker);
            updateMapVisuals();
        }

        // --- Calculate Distance ---
        function calculateTotalDistance() {
            if (routePoints.length < 2) return 0;
            let total = 0;
            for (let i = 0; i < routePoints.length - 1; i++) {
                total += routePoints[i].distanceTo(routePoints[i+1]);
            }
            return (total / 1000).toFixed(2); // In kilometers
        }

        function updateMapVisuals() {
            mainPolyline.setLatLngs(routePoints);
            const dist = calculateTotalDistance();
            document.getElementById('distance-display').innerText = `${dist} km`;
        }

        // --- UI Controls ---
        function setMode(newMode) {
            mode = newMode;
            const btnDraw = document.getElementById('btn-mode-draw');
            const btnRoute = document.getElementById('btn-mode-route');
            const routeSection = document.getElementById('route-section');

            if (mode === 'draw') {
                btnDraw.className = "flex-1 py-2 text-sm font-medium rounded-md bg-blue-600 shadow-sm transition text-white";
                btnRoute.className = "flex-1 py-2 text-sm font-medium rounded-md text-slate-400 hover:text-slate-200 transition";
                routeSection.classList.add('hidden');
                routeSection.classList.remove('flex');
                map.getContainer().style.cursor = 'crosshair';
                showToast('Mode: Manual Draw. Click on map.', 'info');
            } else {
                btnRoute.className = "flex-1 py-2 text-sm font-medium rounded-md bg-blue-600 shadow-sm transition text-white";
                btnDraw.className = "flex-1 py-2 text-sm font-medium rounded-md text-slate-400 hover:text-slate-200 transition";
                routeSection.classList.remove('hidden');
                routeSection.classList.add('flex');
                map.getContainer().style.cursor = 'grab';
                showToast('Mode: Auto Routing.', 'info');
            }
        }

        map.getContainer().style.cursor = 'crosshair';

        function toggleMapStyle() {
            if (isSatellite) {
                map.removeLayer(satelliteLayer);
                streetLayer.addTo(map);
                isSatellite = false;
                showToast('Map changed to Streets Mode');
            } else {
                map.removeLayer(streetLayer);
                satelliteLayer.addTo(map);
                isSatellite = true;
                showToast('Map changed to Satellite Mode');
            }
        }

        function undoLastPoint() {
            if (routePoints.length === 0) {
                showToast('Nothing to undo.', 'warning');
                return;
            }
            routePoints.pop();
            const marker = markers.pop();
            map.removeLayer(marker);
            updateMapVisuals();
        }

        function clearMap() {
            if (routePoints.length === 0) return;
            routePoints = [];
            markers.forEach(m => map.removeLayer(m));
            markers = [];
            updateMapVisuals();
            showToast('Map cleared.', 'success');
        }

        function locateUser() {
            showToast('Finding your location...', 'info');
            map.locate({setView: true, maxZoom: 15});
        }

        map.on('locationfound', function(e) {
            showToast('Location found!', 'success');
        });

        map.on('locationerror', function(e) {
            showToast('Could not access your location.', 'error');
        });

        // --- Auto Routing (Nominatim + OSRM) ---
        async function geocodeAddress(query) {
            try {
                const response = await fetch(`https://nominatim.openstreetmap.org/search?format=json&q=${encodeURIComponent(query)}&limit=1`);
                const data = await response.json();
                if (data && data.length > 0) {
                    return { lat: parseFloat(data[0].lat), lng: parseFloat(data[0].lon) };
                }
                return null;
            } catch (err) {
                console.error(err);
                return null;
            }
        }

        async function calculateRoute() {
            const startInput = document.getElementById('start-location').value;
            const endInput = document.getElementById('end-location').value;

            if (!startInput || !endInput) {
                showToast('Please enter both addresses.', 'warning');
                return;
            }

            showToast('Calculating route...', 'info');

            const startCoords = await geocodeAddress(startInput);
            const endCoords = await geocodeAddress(endInput);

            if (!startCoords || !endCoords) {
                showToast('Could not find one of the addresses.', 'error');
                return;
            }

            try {
                const url = `https://router.project-osrm.org/route/v1/driving/${startCoords.lng},${startCoords.lat};${endCoords.lng},${endCoords.lat}?overview=full&geometries=geojson`;
                const response = await fetch(url);
                const data = await response.json();

                if (data.routes && data.routes.length > 0) {
                    const coords = data.routes[0].geometry.coordinates; 

                    clearMap(); 

                    const path = coords.map(c => L.latLng(c[1], c[0]));

                    path.forEach((latlng, index) => {
                        routePoints.push(latlng);
                        if(index === 0 || index === path.length - 1) {
                            const marker = L.marker(latlng, { icon: dotIcon, interactive: false }).addTo(map);
                            markers.push(marker);
                        }
                    });

                    updateMapVisuals();
                    map.fitBounds(mainPolyline.getBounds(), { padding: [50, 50] });
                    showToast('Route generated successfully!', 'success');
                } else {
                    showToast('Could not generate driving route.', 'error');
                }
            } catch (error) {
                console.error(error);
                showToast('Routing server error.', 'error');
            }
        }

        // --- KML Export ---
        function getKMLString() {
            if (routePoints.length < 2) return null;

            const coordsString = routePoints.map(p => `${p.lng},${p.lat},0`).join(' ');

            return `<?xml version="1.0" encoding="UTF-8"?>
<kml xmlns="http://www.opengis.net/kml/2.2">
  <Document>
    <name>Exported Route</name>
    <description>Created with KML Studio</description>
    <Style id="routeStyle">
      <LineStyle>
        <color>ffeb6325</color>
        <width>5</width>
      </LineStyle>
    </Style>
    <Placemark>
      <name>My Route</name>
      <styleUrl>#routeStyle</styleUrl>
      <LineString>
        <tessellate>1</tessellate>
        <coordinates>
          ${coordsString}
        </coordinates>
      </LineString>
    </Placemark>
  </Document>
</kml>`;
        }

        function downloadKML() {
            const kmlContent = getKMLString();
            if (!kmlContent) {
                showToast('Draw a route (min 2 points) before downloading.', 'warning');
                return;
            }

            let fileName = document.getElementById('filename').value.trim();
            if (!fileName) fileName = "My_Route";
            if (!fileName.toLowerCase().endsWith('.kml')) fileName += '.kml';

            const blob = new Blob([kmlContent], { type: 'application/vnd.google-earth.kml+xml' });
            const url = URL.createObjectURL(blob);

            const a = document.createElement('a');
            a.href = url;
            a.download = fileName;
            document.body.appendChild(a);
            a.click();
            document.body.removeChild(a);
            URL.revokeObjectURL(url);

            showToast(`File ${fileName} downloaded.`, 'success');
        }

        // --- KML Upload ---
        function handleKMLUpload(event) {
            const file = event.target.files[0];
            if (!file) return;

            const reader = new FileReader();
            reader.onload = function(e) {
                const content = e.target.result;
                parseAndDrawKML(content);
                event.target.value = ''; 
            };
            reader.readAsText(file);
        }

        function parseAndDrawKML(xmlString) {
            try {
                const parser = new DOMParser();
                const xmlDoc = parser.parseFromString(xmlString, "text/xml");

                const coordinatesNodes = xmlDoc.getElementsByTagName('coordinates');

                if (coordinatesNodes.length === 0) {
                    showToast('KML file does not contain valid coordinates.', 'error');
                    return;
                }

                clearMap(); 

                const coordsText = coordinatesNodes[0].textContent.trim();
                const points = coordsText.split(/\s+/); 

                points.forEach((p, index) => {
                    const parts = p.split(',');
                    if (parts.length >= 2) {
                        const lng = parseFloat(parts[0]);
                        const lat = parseFloat(parts[1]);

                        if (!isNaN(lat) && !isNaN(lng)) {
                            const latlng = L.latLng(lat, lng);
                            routePoints.push(latlng);

                            if(index === 0 || index === points.length - 1 || points.length < 50) {
                                const marker = L.marker(latlng, { icon: dotIcon, interactive: false }).addTo(map);
                                markers.push(marker);
                            }
                        }
                    }
                });

                if (routePoints.length > 0) {
                    updateMapVisuals();
                    map.fitBounds(mainPolyline.getBounds(), { padding: [50, 50] });
                    showToast('KML file loaded successfully!', 'success');
                } else {
                    showToast('Could not extract coordinates.', 'error');
                }

            } catch (err) {
                console.error(err);
                showToast('Error reading KML file.', 'error');
            }
        }

        // --- Toast Notifications System ---
        function showToast(message, type = 'info') {
            const container = document.getElementById('toast-container');
            const toast = document.createElement('div');

            let colors = "bg-slate-800 border border-slate-600 text-white";
            let icon = "fa-info-circle text-blue-400";

            if(type === 'success') { colors = "bg-emerald-900 border border-emerald-700 text-white"; icon = "fa-check-circle text-emerald-400"; }
            if(type === 'error') { colors = "bg-rose-900 border border-rose-700 text-white"; icon = "fa-exclamation-circle text-rose-400"; }
            if(type === 'warning') { colors = "bg-amber-900 border border-amber-700 text-white"; icon = "fa-triangle-exclamation text-amber-400"; }

            toast.className = `toast-enter ${colors} px-4 py-3 rounded-lg shadow-lg flex items-center gap-3 text-sm font-medium`;
            toast.innerHTML = `<i class="fa-solid ${icon} text-lg"></i> ${message}`;

            container.appendChild(toast);

            setTimeout(() => {
                toast.classList.replace('toast-enter', 'toast-leave');
                setTimeout(() => toast.remove(), 300);
            }, 3000);
        }

        // Welcome message
        setTimeout(() => showToast('Welcome! Choose a mode to start.', 'info'), 500);
