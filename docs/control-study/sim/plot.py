#!/usr/bin/env python3
"""Draws the figures of docs/temperature-control.md as SVG (standard library only)."""
import csv, os

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, '..', 'data')
RESULTS = os.path.join(HERE, '..', 'results')
IMG = os.path.join(HERE, '..', 'img')

# colour blind safe (Okabe-Ito), the grey is for references
BLUE, ORANGE, GREEN, PURPLE, GREY = '#0072B2', '#D55E00', '#009E73', '#CC79A7', '#7a7a7a'
TEXT, MUTED, GRID = '#1f1f1f', '#5c5c5c', '#e3e3e3'


def recording(name, start, end):
    """History csv of the machine: (seconds since start, temperature)."""
    points = []
    with open(os.path.join(DATA, name)) as file:
        for row in csv.DictReader(file):
            if not row['temp_c']:
                continue
            time = float(row['uptime_s'])
            if start <= time <= end:
                points.append((time - start, float(row['temp_c'])))
    return points


def control_log(boot, start, end):
    """Log of /ajax_get_control (one line per second), boot counts the restarts in the file."""
    boots, last = [[]], None
    with open(os.path.join(DATA, 'control_log.txt')) as file:
        for line in file:
            parts = line.strip().split('|')
            if len(parts) != 7:
                continue
            time = float(parts[0]) / 1000
            if last is not None and time < last:
                boots.append([])
            last = time
            boots[-1].append((time, float(parts[1])))
    return [(time - start, temp) for time, temp in boots[boot] if start <= time <= end]


def trace(name, scenario, start, end):
    points = []
    with open(os.path.join(RESULTS, 'trace_%s.csv' % name)) as file:
        for row in csv.DictReader(file):
            time = float(row['t'])
            if row['scenario'] == scenario and start <= time <= end:
                points.append((time - start, float(row['temp'])))
    return points


def chart(filename, title, series, x_label, y_label, y_range, x_range, x_step, y_step, target=None, notes=()):
    """series: list of (label, colour, points, dashed)"""
    width, height = 860, 420
    left, right, top, bottom = 62, 24, 46, 78
    plot_w, plot_h = width - left - right, height - top - bottom
    x0, x1 = x_range
    y0, y1 = y_range

    def px(x): return left + (x - x0) / (x1 - x0) * plot_w
    def py(y): return top + (y1 - y) / (y1 - y0) * plot_h

    out = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" font-family="-apple-system, Segoe UI, Helvetica, Arial, sans-serif">' % (width, height),
           '<rect width="%d" height="%d" fill="#ffffff"/>' % (width, height),
           '<text x="%d" y="26" font-size="16" font-weight="600" fill="%s">%s</text>' % (left, TEXT, title)]
    y = y0
    while y <= y1 + 1e-9:
        out.append('<line x1="%d" y1="%.1f" x2="%d" y2="%.1f" stroke="%s" stroke-width="1"/>' % (left, py(y), left + plot_w, py(y), GRID))
        label = ('%.1f' % y) if y_step < 1 else ('%.0f' % y)
        out.append('<text x="%d" y="%.1f" font-size="12" text-anchor="end" fill="%s">%s</text>' % (left - 8, py(y) + 4, MUTED, label))
        y += y_step
    x = x0
    while x <= x1 + 1e-9:
        out.append('<line x1="%.1f" y1="%d" x2="%.1f" y2="%d" stroke="%s" stroke-width="1"/>' % (px(x), top + plot_h, px(x), top + plot_h + 5, MUTED))
        out.append('<text x="%.1f" y="%d" font-size="12" text-anchor="middle" fill="%s">%.0f</text>' % (px(x), top + plot_h + 20, MUTED, x))
        x += x_step
    out.append('<text x="%.1f" y="%d" font-size="12" text-anchor="middle" fill="%s">%s</text>' % (left + plot_w / 2, top + plot_h + 40, MUTED, x_label))
    out.append('<text x="16" y="%.1f" font-size="12" text-anchor="middle" fill="%s" transform="rotate(-90 16 %.1f)">%s</text>' % (top + plot_h / 2, MUTED, top + plot_h / 2, y_label))
    if target is not None:
        out.append('<line x1="%d" y1="%.1f" x2="%d" y2="%.1f" stroke="%s" stroke-width="1" stroke-dasharray="4 4"/>' % (left, py(target), left + plot_w, py(target), MUTED))
        out.append('<text x="%d" y="%.1f" font-size="11" text-anchor="end" fill="%s">target</text>' % (left + plot_w - 4, py(target) - 5, MUTED))
    out.append('<clipPath id="plot"><rect x="%d" y="%d" width="%d" height="%d"/></clipPath>' % (left, top, plot_w, plot_h))
    for label, colour, points, dashed in series:
        path = ' '.join('%s%.1f %.1f' % ('M' if index == 0 else 'L', px(x), py(min(max(y, y0 - 1), y1 + 1))) for index, (x, y) in enumerate(points))
        out.append('<path d="%s" fill="none" stroke="%s" stroke-width="2" stroke-linejoin="round" clip-path="url(#plot)"%s/>' % (path, colour, ' stroke-dasharray="6 4"' if dashed else ''))
    for x, y, text in notes:
        out.append('<text x="%.1f" y="%.1f" font-size="12" fill="%s">%s</text>' % (px(x), py(y), TEXT, text))
    # legend
    lx = left
    for label, colour, points, dashed in series:
        out.append('<line x1="%d" y1="%d" x2="%d" y2="%d" stroke="%s" stroke-width="2"%s/>' % (lx, height - 14, lx + 22, height - 14, colour, ' stroke-dasharray="6 4"' if dashed else ''))
        out.append('<text x="%d" y="%d" font-size="12" fill="%s">%s</text>' % (lx + 28, height - 10, TEXT, label))
        lx += 44 + 7 * len(label)
    out.append('</svg>')
    os.makedirs(IMG, exist_ok=True)
    with open(os.path.join(IMG, filename), 'w') as file:
        file.write('\n'.join(out) + '\n')


def aligned(points, drop=0.15, lead=15):
    """Shifts a recording so that the brew (first drop below the start level) is at 0."""
    base = sum(temp for _, temp in points[:20]) / 20
    start = next(time for time, temp in points if temp < base - drop)
    return [(time - start, temp) for time, temp in points if time - start >= -lead]


# 1 - measured response of the sensor to one second of full heater power
with open(os.path.join(HERE, 'response.txt')) as file:
    values = [float(line) for line in file][:60]
total, response = 0, [(0, 0)]
for second, value in enumerate(values):
    total += value
    response.append((second + 1, total))
chart('response.svg', 'Sensor after one second of full heater power (measured)', [('change of the sensor temperature', BLUE, response, False)],
      'seconds after the pulse', '°C', (0, 2), (0, 60), 10, 0.5,
      notes=[(19, 1.78, 'peak +1.7 °C after 17 s'), (44, 0.95, 'still falling, +0.6 °C after 60 s')])

# 2 - idle on the machine
chart('idle-measured.svg', 'Idle on the machine: three controllers (measured)', [
    ('PID, sharper gains', ORANGE, recording('last10.csv', 18140, 18320), False),
    ('PID', GREY, recording('shot5.csv', 1085, 1265), False),
    ('observer based (final)', BLUE, control_log(-1, 480, 660), False)],
    'seconds', 'sensor °C', (94.4, 96.0), (0, 180), 30, 0.2, target=95)

# 3 - a brew on the machine
chart('brew-measured.svg', 'A brew on the machine: three controllers (measured)', [
    ('PID, sharper gains', ORANGE, aligned(recording('last10.csv', 18300, 18416)), False),
    ('PID', GREY, aligned(recording('shot5.csv', 1325, 1480)), False),
    ('observer based (final)', BLUE, aligned(control_log(-1, 215, 420)), False)],
    'seconds after the temperature starts to fall', 'sensor °C', (93.0, 97.0), (-15, 150), 15, 0.5, target=95)

# 4 - a brew in the simulation
chart('brew-simulated.svg', 'The same brew load in the simulation: four controllers', [
    ('PID', GREY, trace('pid', 'brew', 290, 460), False),
    ('PID, sharper gains', ORANGE, trace('pid_sharp', 'brew', 290, 460), False),
    ('prediction with load estimate', GREEN, trace('predictor', 'brew', 290, 460), False),
    ('observer based (final)', BLUE, trace('observer', 'brew', 290, 460), False)],
    'seconds (the brew starts at 10)', 'sensor °C', (93.0, 97.0), (0, 170), 10, 0.5, target=95)

# 5 - wake up from standby
chart('wake-up.svg', 'Wake up from standby at 88 °C: simulation and one measurement', [
    ('PID, measured on the machine', GREY, recording('shot2.csv', 5084.5, 5205), True),
    ('PID, simulated', GREY, trace('pid', 'wake', 0, 120), False),
    ('prediction with load estimate', GREEN, trace('predictor', 'wake', 0, 120), False),
    ('observer based (final)', BLUE, trace('observer', 'wake', 0, 120), False)],
    'seconds after wake up', 'sensor °C', (88, 100), (0, 120), 10, 2, target=95)

print('figures written to', os.path.normpath(IMG))
