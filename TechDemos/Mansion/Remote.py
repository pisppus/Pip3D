import os
import sys
import time

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Tools", "Utils"))
from Common import Parser, fail, info, warn

WINDOW = (360, 90)
KEYS = {
    "r": b"R",
    "e": b"E",
    "k": b"K",
    "t": b"T",
}
def connect(port, baud):
    if not port:
        found = sorted(list_ports.comports(), key=lambda p: (p.vid != 0x1A86, p.device))
        if not found:
            warn("no serial port found, use --port to select one")
            return None
        port = found[0].device
    try:
        link = serial.Serial(port, baud, timeout=0, write_timeout=0.2, rtscts=False, dsrdtr=False)
    except serial.SerialException as error:
        warn(f"cannot open {port}: {error}")
        return None
    link.dtr = False
    link.rts = False
    time.sleep(0.3)
    info(f"connected to {port} at {baud} baud")
    return link


def send(link, data):
    try:
        link.write(data + b"\n")
        return True
    except (AttributeError, serial.SerialException, OSError):
        return False


def main():
    ap = Parser(__file__, "Controls Mansion on a board with a keyboard and mouse.", sections=[
        ("controls", [
            ("W A S D, mouse", "move and look"),
            ("Shift, Ctrl, Space", "run, crouch and jump"),
            ("Left mouse button, R", "shoot and reload"),
            ("E, K, T", "use a door, restore the chandelier and toggle the camera tour"),
            ("Enter, Esc", "capture the mouse; release it or quit"),
        ]),
    ])
    ap.add_argument("--port", help="serial port (default: first CH34x)")
    ap.add_argument("--baud", type=int, default=921600, help="serial speed (default: 921600)")
    ap.add_argument("--mouse", type=float, default=0.18, help="degrees per pixel of mouse movement (default: 0.18)")
    args = ap.parse_args()

    global pygame, serial, list_ports
    os.environ.setdefault("PYGAME_HIDE_SUPPORT_PROMPT", "1")
    try:
        import pygame
        import serial
        from serial.tools import list_ports
    except ImportError as error:
        fail(f"{error.name} is missing: install pygame and pyserial")

    pygame.init()
    screen = pygame.display.set_mode(WINDOW)
    pygame.display.set_caption("Mansion Remote")
    font = pygame.font.SysFont("monospace", 13)
    clock = pygame.time.Clock()
    link = connect(args.port, args.baud)
    retry = time.time() + 2

    scan = {getattr(pygame, "KSCAN_" + c.upper()): c for c in "abcdefghijklmnopqrstuvwxyz"}
    held = set()
    grabbed = False

    def grab(on):
        nonlocal grabbed
        grabbed = on
        pygame.event.set_grab(on)
        pygame.mouse.set_visible(not on)
        pygame.mouse.set_pos(WINDOW[0] // 2, WINDOW[1] // 2)
        pygame.mouse.get_rel()

    grab(True)
    running = True
    while running:
        clock.tick(60)
        for event in pygame.event.get():
            if event.type == pygame.QUIT:
                running = False
            elif event.type == pygame.KEYDOWN:
                key = scan.get(event.scancode)
                if event.key == pygame.K_ESCAPE:
                    if grabbed:
                        grab(False)
                    else:
                        running = False
                elif event.key == pygame.K_RETURN:
                    grab(not grabbed)
                elif key in KEYS and grabbed:
                    send(link, KEYS[key])
                if key:
                    held.add(key)
                held.add(event.key)
            elif event.type == pygame.KEYUP:
                held.discard(scan.get(event.scancode))
                held.discard(event.key)
            elif event.type == pygame.MOUSEBUTTONDOWN and event.button == 1:
                if grabbed:
                    send(link, b"F")
                else:
                    grab(True)

        if grabbed:
            mx, my = pygame.mouse.get_rel()
            pygame.mouse.set_pos(WINDOW[0] // 2, WINDOW[1] // 2)
            pygame.mouse.get_rel()
            forward = ("w" in held) - ("s" in held)
            right = ("d" in held) - ("a" in held)
            flags = (pygame.K_SPACE in held) | (pygame.K_LSHIFT in held) << 1 | (pygame.K_LCTRL in held) << 2
            if forward or right or mx or my or flags:
                line = f"M:{forward},{right},0,{-mx * args.mouse:.3f},{-my * args.mouse:.3f},{flags}".encode()
                if not send(link, line):
                    link = None

        if link is None and time.time() > retry:
            link = connect(args.port, args.baud)
            retry = time.time() + 2
        if link:
            try:
                link.read(65536)
            except (serial.SerialException, OSError):
                link = None

        screen.fill((16, 16, 16))
        screen.blit(font.render("connected" if link else "no board", True, (240, 240, 240) if link else (200, 90, 90)), (12, 10))
        hint = "Enter: capture mouse    Esc: release / quit"
        screen.blit(font.render(hint, True, (160, 160, 160)), (12, 38))
        pygame.display.flip()

    grab(False)
    pygame.quit()
    if link:
        link.close()


if __name__ == "__main__":
    main()
