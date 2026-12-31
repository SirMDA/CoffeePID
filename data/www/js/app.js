// setup routing
window.addEventListener('load', appInit);
window.addEventListener('hashchange', hashChanged);

function appInit() {
    // check for hash, default to home
    var hash = window.location.hash.substr(1);
    if (hash.length === 0) {
        window.location.hash = '#home';
    } else {
        route(hash);
    }
}

function hashChanged(event) {
    var hash = window.location.hash.substr(1);
    route(hash);
}

var updateHomeTempIntervalId = null;
var updateTimerLabelIntervalId = null;
var updateChartIntervalId = null;

function route(hash) {
    if (updateHomeTempIntervalId !== null) clearInterval(updateHomeTempIntervalId);
    if (updateTimerLabelIntervalId !== null) clearInterval(updateTimerLabelIntervalId);
    if (updateChartIntervalId !== null) clearInterval(updateChartIntervalId);

    // animate old content -> fade out
    var oldContent = $('#contentContainer').children();
            
    if (oldContent.length > 0) {
        oldContent.fadeOut(200);
    }

    var newContent;

    switch (hash) {
        case 'home':
            newContent = $(getHomeContent()).hide();

            setTimeout(function() {
                $('#contentContainer').html(newContent);
                updateHomeTemp();
                // and repeat every 750 ms
                updateHomeTempIntervalId = setInterval(updateHomeTemp, 750);
                // also add timer to update timer label
                updateTimerLabelIntervalId = setInterval(updateTimerLabel, 1000);
                newContent.fadeIn(200);
            }, oldContent.length > 0 ? 200 : 0);
            break;
        case 'chart':
            newContent = $(getChartContent()).hide();

            setTimeout(function() {
                $('#contentContainer').html(newContent);
                newContent.fadeIn(200);
                initChart();
                // new samples arrive every 250 ms, fetch them once a second
                updateChartIntervalId = setInterval(updateChart, 1000);
            }, oldContent.length > 0 ? 200 : 0);
            break;
        case 'settings':
            newContent = $(getSettingsContent()).hide();

            setTimeout(function() {
                $('#contentContainer').html(newContent);
                initSettings();
                newContent.first().fadeIn(200);
            }, oldContent.length > 0 ? 200 : 0);
            break;
        default:
            window.location.hash = '#home';
            return;
    }
}

function initSettings() {
    $('[data-toggle="tooltip"]').tooltip();
    $('input[type="number"]').inputSpinner();

    $('#wifiConfirmationModal').on('shown.bs.modal', function() {
        // FIXME: check if PW is needed, working anyway
        $('#inputClientPassword').focus();
    });
    
    $('#tempSettingsForm').submit(function(event){
        event.preventDefault();
        postSettings('temp');
    });

    $('#inputClientPassword').on('input', function (event) {
        var currentValue = $('#inputClientPassword').val();

        if (currentValue.length == 0 || currentValue.length >= 8) {
            $('#postWifiClientSettingsButton').prop('disabled', false);
        } else {
            $('#postWifiClientSettingsButton').prop('disabled', true);
        }
    });

    $('#inputApPassword').on('input', function (event) {
        var currentValue = $('#inputApPassword').val();

        if (currentValue.length == 0 || currentValue.length >= 8) {
            $('#postWifiApSettingsButton').prop('disabled', false);
        } else {
            $('#postWifiApSettingsButton').prop('disabled', true);
        }
    });

    $.ajax({
        type: 'GET',
        url: '/ajax_get_settings',
        success : function(responseData) {
            if (responseData.wifi_ap_password.length > 0) {
                $('#buttonAP').html(responseData.wifi_ap_ssid + ' / ' + responseData.wifi_ap_password);
            } else {
                $('#buttonAP').html(responseData.wifi_ap_ssid);
            }

            var clientSSID = (responseData.wifi_client_ssid.length == 0) ? "Select network" : responseData.wifi_client_ssid;
            $('#buttonSSID').html(clientSSID);
            
            if (responseData.preferred_wifi_mode == 'client') {
                $('#preferredWifiModeClient').prop('checked', true);
            } else {
                $('#preferredWifiModeAP').prop('checked', true);
            }

            // change event for radio buttons only fired on check
            $('#preferredWifiModeClient, #preferredWifiModeAP').on('change', function() {
                postSettings('change_wifi_mode');
            });

            $('#inputApSSID').val(responseData.wifi_ap_ssid);
            $('#inputApPassword').val(responseData.wifi_ap_password);

            $('#inputTargetTemp').val(Number(responseData.target_temp));
            $('#inputSteamTemp').val(Number(responseData.steam_temp));
        }
    });
}

// *********************
// ***** SETTINGS ******
// *********************
function loadWifis() {
    $('#modalSpinner').show();
    $('#modalTable').hide();

    $('#wifiSelectionModal').modal('show');

    $.ajax({
        type: 'GET',
        url: '/ajax_get_wifis',
        success : function(responseData) {
            var modalBody = '';
            
            for (var counter = 0; counter < responseData.wifis.length; counter++) {
                var signalStrengthClass;
            
                if (responseData.wifis[counter].rssi < -73) {
                    signalStrengthClass = 'signal-poor';
                } else if (responseData.wifis[counter].rssi < -65) {
                    signalStrengthClass = 'signal-ok';
                } else {
                    signalStrengthClass = 'signal-good';
                }

                modalBody += '<tr onclick="wifiSelected(' + String(counter) + ')"><td id="ssidCol' + String(counter) + '">' + responseData.wifis[counter].ssid + '</td><td><div class="mx-auto signal-circle ' + signalStrengthClass + '"></td><td class="text-center" id="encryptionCol' + String(counter) + '">' + ((responseData.wifis[counter].encryption == 'None') ? '' : '<img src="img/lock.svg" width="20" height="20" alt="wifi encryption" />')  + '</td></tr>';
            }

            $('#wifiTableBody').html(modalBody);

            $('#modalSpinner').hide();
            $('#modalTable').show();
        },
        error: function() {
            // hide wifi selection modal
            $('#wifiSelectionModal').modal('hide');
        }
    });
}

function wifiSelected(index) {
    var ssid = $('#ssidCol' + index).html();
    var encryption = $('#encryptionCol' + index).html();

    // hide wifi selection modal
    $('#wifiSelectionModal').modal('hide');

    $('#inputClientSSID').val(ssid);
    $('#inputClientPassword').val('');

    // show / hide password field
    if (encryption.length > 0) {
        $('#passwordRegion').removeClass('d-none');
    } else {
        $('#passwordRegion').addClass('d-none');
    }

    // show pw / confirmation modal
    $('#wifiConfirmationModal').modal('show');
}

function showAPModeDialog() {
    $('#wifiCredentialsModal').modal('show');
}

function postSettings(section) {
    var dataString = '';
    
    switch (section) {
        case 'wifi_client':
            dataString += 'wifi_client_ssid=' + $('#inputClientSSID').val();
            dataString += '&wifi_client_password=' + $('#inputClientPassword').val();

            $('#wifiConfirmationModal').modal('hide');
            break;
        case 'wifi_ap':
            dataString += 'wifi_ap_ssid=' + $('#inputApSSID').val();
            dataString += '&wifi_ap_password=' + $('#inputApPassword').val();

            $('#wifiCredentialsModal').modal('hide');
            break;
        case 'temp':
            dataString += 'target_temp=' + $('#inputTargetTemp').val();
            dataString += '&steam_temp=' + $('#inputSteamTemp').val();
            break;
        case 'reboot':
            dataString += 'reboot=true';
            break;
        case 'change_wifi_mode':
            dataString += 'preferred_wifi_mode=' + ($('#preferredWifiModeClient').prop('checked') ? 'client' : 'ap');
            break;
    }

    $.ajax({
        type: 'POST',
        url: '/ajax_set_settings',
        data: dataString,
        success : function(text) {
            // as the user may want to reboot additionally, don't redirect automatically
            /*
            if (section != 'change_wifi_mode') {
                window.location.hash = '#home';
            }
            */
        }
    });
}

// *********************
// ******* HOME ********
// *********************
var espBootTime = null;
var espStandBy = false;
var espStandByTime = null;
var espSteaming = false;

function updateHomeTemp() {
    $.ajax({
        type: 'GET',
        url: '/ajax_get_temp',
        timeout: 2000,
        success : function(tempString){
            var resultComponents = tempString.split('|');

            var currentTemperature = Number(resultComponents[1]);
            $('#currentTemp').html(currentTemperature.toFixed(1));

            // not needed for now
            // var targetTemperature = Number(resultComponents[0]);

            $('#state-circle').removeClass('heating-on');
            $('#state-circle').removeClass('cool-off');

            // isHeating
            var isHeating = Boolean(Number(resultComponents[2]));

            if (isHeating) {
                $('#state-circle').addClass('heating-on');
            } else {
                $('#state-circle').addClass('cool-off');
            }

            // esp uptime
            if (espBootTime == null) {
                espBootTime =  new Date(Date.now() - Number(resultComponents[3]));

                $('#timerLabel').prop('hidden', false);
            }

            // isStandBy
            var isStandBy = Boolean(Number(resultComponents[4]));

            espStandBy = isStandBy;

            // the content is created again on every visit, so always set the state
            $('#standByBox').prop('hidden', !espStandBy);

            // steam mode
            espSteaming = Boolean(Number(resultComponents[6]));

            $('#steamBox').prop('hidden', espStandBy);
            $('#steamButton').html(espSteaming ? 'Stop steam' : 'Steam');
            $('#steamInfo').prop('hidden', !espSteaming);

            if (espSteaming) {
                $('#steamInfo').html('Steam mode &middot; target ' + Number(resultComponents[8]).toFixed(0) + ' &deg;C &middot; ' + msToTime(Number(resultComponents[7])) + ' left');
            }

            // remaining time until standby
            espStandByTime = espStandBy ? null : new Date(Date.now() + Number(resultComponents[5]));
            updateTimerLabel();
        },
        error: function() {
            // reset on error
            $('#state-circle').removeClass('heating-on');
            $('#state-circle').removeClass('cool-off');

            $('#currentTemp').html('--&nbsp;');

            espBootTime = null;
            espStandBy = false;
            espStandByTime = null;

            $('#standByBox').prop('hidden', true);
            $('#standByCountdown').prop('hidden', true);
            $('#steamBox').prop('hidden', true);
            $('#timerLabel').prop('hidden', true);
        }
    });
}

function updateTimerLabel() {
    if (espBootTime != null) {
        var elapsedTime = (Date.now() - espBootTime);

        var timerText = msToTime(elapsedTime);

        $('#timerLabel').html(timerText);
    }

    if (espStandByTime != null) {
        var remainingTime = Math.max(0, espStandByTime - Date.now());

        $('#standByCountdown').html('standby in ' + msToTime(remainingTime)).prop('hidden', false);
    } else {
        $('#standByCountdown').prop('hidden', true);
    }
}

function toggleSteam() {
    $('#steamButton').prop('disabled', true);

    $.ajax({
        type: 'POST',
        url: '/ajax_set_steam',
        data: 'steam=' + (espSteaming ? 'false' : 'true'),
        timeout: 4000,
        success: function() {
            // show the new state right away
            updateHomeTemp();
        },
        complete: function() {
            $('#steamButton').prop('disabled', false);
        }
    });
}

function wakeUp() {
    $('#wakeUpButton').prop('disabled', true);

    $.ajax({
        type: 'POST',
        url: '/ajax_set_standby',
        data: 'standby=false',
        timeout: 4000,
        success: function() {
            // show the new state right away
            updateHomeTemp();
        },
        complete: function() {
            $('#wakeUpButton').prop('disabled', false);
        }
    });
}

function msToTime(s) {
    var ms = s % 1000;
    s = (s - ms) / 1000;
    var secs = s % 60;
    s = (s - secs) / 60;
    var mins = s;
  
    return mins + ':' + ('0' + String(secs)).slice(-2);
  }

// *********************
// ******* CHART *******
// *********************
// keep up to 30 minutes in the browser (the device itself keeps 10)
var CHART_MAX_SAMPLES = 7200;

var CHART_COLORS = {
    text: '#efefef',
    textSecondary: '#9c9c9c',
    grid: 'rgba(255, 255, 255, 0.1)',
    temp: '#338ced',
    heat: '#e76624',
    surface: '#191919'
};

// samples[i] belongs to the sequence number base + i
var chartData = null;
var chartRange = 120;
var chartPausedEnd = null;
var chartHoverSeq = null;
var chartRequestRunning = false;
var chartView = null;

window.addEventListener('resize', drawChart);

function resetChartData(base) {
    chartData = { base: base, temps: [], heat: [], interval: 250, start: 0, target: null, heating: false, standby: false };
}

function initChart() {
    resetChartData(0);
    chartPausedEnd = null;
    chartHoverSeq = null;
    chartRequestRunning = false;

    $('.chart-seg button').on('click', function() {
        chartRange = Number($(this).attr('data-range'));
        markChartRange();
        drawChart();
    });

    $('#chartPause').on('click', function() {
        if (chartPausedEnd === null) {
            chartPausedEnd = chartData.base + chartData.temps.length;
            $(this).html('Resume');
        } else {
            chartPausedEnd = null;
            $(this).html('Pause');
        }

        drawChart();
    });

    var canvas = document.getElementById('chartCanvas');
    canvas.addEventListener('pointerdown', chartPointerMoved);
    canvas.addEventListener('pointermove', chartPointerMoved);
    canvas.addEventListener('pointerleave', function(event) {
        // keep the readout on touch devices, there is no hover to bring it back
        if (event.pointerType === 'mouse') {
            chartHoverSeq = null;
            drawChart();
        }
    });

    markChartRange();
    updateChart();
}

function markChartRange() {
    $('.chart-seg button').each(function() {
        var isActive = Number($(this).attr('data-range')) === chartRange;
        $(this).toggleClass('active', isActive).attr('aria-pressed', String(isActive));
    });
}

function updateChart() {
    if (chartRequestRunning || chartData === null) return;
    chartRequestRunning = true;

    $.ajax({
        type: 'GET',
        url: '/ajax_get_history',
        data: { since: chartData.base + chartData.temps.length },
        dataType: 'text',
        timeout: 4000,
        success: function(responseText) {
            chartRequestRunning = false;
            if (document.getElementById('chartCanvas') === null) return;

            addChartSamples(responseText);
            updateChartLabels(true);
            drawChart();
        },
        error: function() {
            chartRequestRunning = false;
            if (document.getElementById('chartCanvas') === null) return;

            updateChartLabels(false);
        }
    });
}

// first line: first seq|total|interval ms|start ms|uptime ms|target|heating|standby
// then one line per sample: temp in 1/100 °C (empty without a reading),heating
function addChartSamples(responseText) {
    var lines = responseText.split('\n');
    var header = lines[0].split('|');
    var firstSeq = Number(header[0]);

    // the device was rebooted or we missed more than it keeps -> start over
    if (firstSeq !== chartData.base + chartData.temps.length) {
        resetChartData(firstSeq);

        if (chartPausedEnd !== null) {
            chartPausedEnd = null;
            $('#chartPause').html('Pause');
        }

        chartHoverSeq = null;
    }

    chartData.interval = Number(header[2]);
    chartData.start = Number(header[3]);
    chartData.target = Number(header[5]);
    chartData.heating = header[6] === '1';
    chartData.standby = header[7] === '1';

    for (var index = 1; index < lines.length; index++) {
        if (lines[index].length === 0) continue;

        var parts = lines[index].split(',');
        chartData.temps.push(parts[0].length > 0 ? Number(parts[0]) / 100 : null);
        chartData.heat.push(parts[1] === '1' ? 1 : 0);
    }

    var overflow = chartData.temps.length - CHART_MAX_SAMPLES;
    if (overflow > 0) {
        chartData.temps.splice(0, overflow);
        chartData.heat.splice(0, overflow);
        chartData.base += overflow;
    }
}

function updateChartLabels(isConnected) {
    var latest = chartData.temps.length > 0 ? chartData.temps[chartData.temps.length - 1] : null;

    if (!isConnected) {
        $('#chartTemp').html('--');
        $('#chartState').html('no connection');
        return;
    }

    $('#chartTemp').html(latest === null ? '--' : latest.toFixed(1));
    $('#chartTarget').html('target ' + chartData.target.toFixed(1) + ' &deg;C');

    if (latest === null) {
        $('#chartState').html('no sensor reading');
    } else if (chartData.standby) {
        $('#chartState').html('standby');
    } else {
        $('#chartState').html(chartData.heating ? 'heating' : 'heater off');
    }
}

// the visible part of the data, shared by drawing and the pointer handling
function getChartView(canvas) {
    var width = canvas.clientWidth;
    var height = canvas.clientHeight;
    var count = Math.round(chartRange * 1000 / chartData.interval);
    var endSeq = (chartPausedEnd !== null) ? chartPausedEnd : chartData.base + chartData.temps.length;

    var view = {
        width: width,
        height: height,
        left: 40,
        right: width - 12,
        top: 10,
        bottom: height - 50,
        count: count,
        startSeq: endSeq - count,
        endSeq: endSeq
    };

    view.xOf = function(seq) {
        return view.left + (seq - view.startSeq) / count * (view.right - view.left);
    };

    view.tempAt = function(seq) {
        var index = seq - chartData.base;
        return (index >= 0 && index < chartData.temps.length) ? chartData.temps[index] : null;
    };

    view.heatAt = function(seq) {
        var index = seq - chartData.base;
        return (index >= 0 && index < chartData.heat.length) ? chartData.heat[index] : 0;
    };

    return view;
}

function niceChartStep(span, maxTicks) {
    var steps = [0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 50];

    for (var index = 0; index < steps.length; index++) {
        if (span / steps[index] <= maxTicks) return steps[index];
    }

    return 100;
}

function formatChartAge(seconds) {
    if (seconds < 0.05) return '0 s';
    if (seconds < 60) return '-' + (Math.round(seconds * 10) / 10) + ' s';

    var wholeSeconds = Math.round(seconds);
    return '-' + Math.floor(wholeSeconds / 60) + ':' + ('0' + (wholeSeconds % 60)).slice(-2);
}

function drawChart() {
    var canvas = document.getElementById('chartCanvas');
    if (canvas === null || chartData === null) return;

    var view = getChartView(canvas);
    chartView = view;

    // sharp lines on high resolution displays
    var scale = window.devicePixelRatio || 1;
    if (canvas.width !== Math.round(view.width * scale) || canvas.height !== Math.round(view.height * scale)) {
        canvas.width = Math.round(view.width * scale);
        canvas.height = Math.round(view.height * scale);
    }

    var context = canvas.getContext('2d');
    context.setTransform(scale, 0, 0, scale, 0, 0);
    context.clearRect(0, 0, view.width, view.height);
    context.font = '12px -apple-system, "Segoe UI", Roboto, sans-serif';

    // value range and stats of the visible samples
    var min = Infinity, max = -Infinity, sum = 0, valueCount = 0;

    for (var seq = Math.max(view.startSeq, chartData.base); seq < view.endSeq; seq++) {
        var value = view.tempAt(seq);
        if (value === null) continue;

        min = Math.min(min, value);
        max = Math.max(max, value);
        sum += value;
        valueCount++;
    }

    if (valueCount === 0) {
        context.fillStyle = CHART_COLORS.textSecondary;
        context.textAlign = 'center';
        context.fillText('no data yet', view.width / 2, view.height / 2);
        $('#chartStats').html('&nbsp;');
        $('#chartTip').prop('hidden', true);
        return;
    }

    $('#chartStats').html('min ' + min.toFixed(2) + ' &middot; max ' + max.toFixed(2) + ' &middot; avg ' + (sum / valueCount).toFixed(2) + ' &middot; &Delta; ' + (max - min).toFixed(2) + ' &deg;C');

    // the target line should be visible while it is close to the data
    var low = min, high = max;
    var target = chartData.target;
    var showTarget = target !== null && target > min - 15 && target < max + 15;

    if (showTarget) {
        low = Math.min(low, target);
        high = Math.max(high, target);
    }

    if (high - low < 2) {
        var center = (high + low) / 2;
        low = center - 1;
        high = center + 1;
    }

    var step = niceChartStep(high - low, 5);
    low = Math.floor(low / step - 0.25) * step;
    high = Math.ceil(high / step + 0.25) * step;

    var yOf = function(temp) {
        return view.bottom - (temp - low) / (high - low) * (view.bottom - view.top);
    };

    // grid and temp axis
    context.lineWidth = 1;
    context.textAlign = 'right';
    context.textBaseline = 'middle';

    for (var tick = low; tick <= high + step / 2; tick += step) {
        var tickY = Math.round(yOf(tick)) + 0.5;

        context.strokeStyle = CHART_COLORS.grid;
        context.beginPath();
        context.moveTo(view.left, tickY);
        context.lineTo(view.right, tickY);
        context.stroke();

        context.fillStyle = CHART_COLORS.textSecondary;
        context.fillText(step < 1 ? tick.toFixed(1) : String(Math.round(tick)), view.left - 6, tickY);
    }

    // time axis
    context.textBaseline = 'alphabetic';

    for (var part = 0; part <= 4; part++) {
        var tickX = view.left + (view.right - view.left) * part / 4;
        var label = (part === 4) ? (chartPausedEnd !== null ? 'paused' : 'now') : formatChartAge(chartRange * (4 - part) / 4);

        context.textAlign = (part === 0) ? 'left' : (part === 4 ? 'right' : 'center');
        context.fillStyle = CHART_COLORS.textSecondary;
        context.fillText(label, tickX, view.height - 6);
    }

    // lane below the plot: heater state
    var laneTop = view.bottom + 8;
    var lanes = [{ valueAt: view.heatAt, color: CHART_COLORS.heat, top: laneTop }];

    for (var lane = 0; lane < lanes.length; lane++) {
        context.fillStyle = CHART_COLORS.grid;
        context.fillRect(view.left, lanes[lane].top, view.right - view.left, 6);
        context.fillStyle = lanes[lane].color;

        var runStart = null;

        for (var laneSeq = Math.max(view.startSeq, chartData.base); laneSeq <= view.endSeq; laneSeq++) {
            var isOn = laneSeq < view.endSeq && lanes[lane].valueAt(laneSeq) === 1;

            if (isOn && runStart === null) runStart = laneSeq;

            if (!isOn && runStart !== null) {
                var runLeft = view.xOf(runStart);
                context.fillRect(runLeft, lanes[lane].top, Math.max(1, view.xOf(laneSeq) - runLeft), 6);
                runStart = null;
            }
        }
    }

    // target line
    if (showTarget) {
        var targetY = Math.round(yOf(target)) + 0.5;

        context.strokeStyle = CHART_COLORS.textSecondary;
        context.setLineDash([4, 4]);
        context.beginPath();
        context.moveTo(view.left, targetY);
        context.lineTo(view.right, targetY);
        context.stroke();
        context.setLineDash([]);
    }

    // temp line, interrupted where a reading is missing
    context.strokeStyle = CHART_COLORS.temp;
    context.lineWidth = 2;
    context.lineJoin = 'round';
    context.beginPath();

    var penDown = false;

    for (var lineSeq = Math.max(view.startSeq, chartData.base); lineSeq < view.endSeq; lineSeq++) {
        var temp = view.tempAt(lineSeq);

        if (temp === null) {
            penDown = false;
            continue;
        }

        if (penDown) {
            context.lineTo(view.xOf(lineSeq), yOf(temp));
        } else {
            context.moveTo(view.xOf(lineSeq), yOf(temp));
            penDown = true;
        }
    }

    context.stroke();

    // crosshair and readout
    var hoverTemp = (chartHoverSeq !== null && chartHoverSeq >= view.startSeq && chartHoverSeq < view.endSeq) ? view.tempAt(chartHoverSeq) : null;

    if (hoverTemp === null) {
        $('#chartTip').prop('hidden', true);
        return;
    }

    var hoverX = view.xOf(chartHoverSeq);
    var hoverY = yOf(hoverTemp);

    context.strokeStyle = CHART_COLORS.textSecondary;
    context.lineWidth = 1;
    context.beginPath();
    context.moveTo(Math.round(hoverX) + 0.5, view.top);
    context.lineTo(Math.round(hoverX) + 0.5, laneTop + 6);
    context.stroke();

    context.fillStyle = CHART_COLORS.temp;
    context.strokeStyle = CHART_COLORS.surface;
    context.lineWidth = 2;
    context.beginPath();
    context.arc(hoverX, hoverY, 5, 0, Math.PI * 2);
    context.fill();
    context.stroke();

    var age = (view.endSeq - 1 - chartHoverSeq) * chartData.interval / 1000;

    $('#chartTipValue').text(hoverTemp.toFixed(2) + ' \u00B0C');
    $('#chartTipInfo').text(formatChartAge(age) + ' \u00B7 heater ' + (view.heatAt(chartHoverSeq) === 1 ? 'on' : 'off'));

    // keep the readout inside the plot, on the side with more room
    var tip = $('#chartTip').prop('hidden', false);
    var tipWidth = tip.outerWidth();
    var tipLeft = (hoverX > view.width / 2) ? hoverX - tipWidth - 10 : hoverX + 10;

    tip.css({ left: Math.max(0, Math.min(view.width - tipWidth, tipLeft)) + 'px', top: view.top + 'px' });
}

function chartPointerMoved(event) {
    if (chartView === null || chartData === null) return;

    var canvas = document.getElementById('chartCanvas');
    var pointerX = event.clientX - canvas.getBoundingClientRect().left;
    var view = chartView;
    var seq = Math.round(view.startSeq + (pointerX - view.left) / (view.right - view.left) * view.count);

    seq = Math.max(Math.max(view.startSeq, chartData.base), Math.min(view.endSeq - 1, seq));

    // snap to the nearest sample with a reading
    var nearest = null;

    for (var offset = 0; offset <= 40 && nearest === null; offset++) {
        if (view.tempAt(seq - offset) !== null && seq - offset >= view.startSeq) nearest = seq - offset;
        else if (view.tempAt(seq + offset) !== null && seq + offset < view.endSeq) nearest = seq + offset;
    }

    chartHoverSeq = nearest;
    drawChart();
}
