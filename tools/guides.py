"""Build individual A4 handouts. Run from the repository root."""
from pathlib import Path
from reportlab.pdfgen.canvas import Canvas
from reportlab.lib.colors import HexColor
from reportlab.lib.pagesizes import A4
from reportlab.lib.utils import simpleSplit
from reportlab.graphics.barcode.qr import QrCodeWidget
from reportlab.graphics.shapes import Drawing
from reportlab.graphics import renderPDF
folder=Path('web/guides')
folder.mkdir(exist_ok=True)
join=('Join your PocketSPL network','On your phone, choose PocketSPL followed by the serial suffix, for example PocketSPL 0007. The default password is pocketspl. Stay connected if the phone warns that there is no internet.')
openapp=('Open the controls','While connected to PocketSPL, open http://192.168.4.1 in Safari or Chrome. If your installer already connected it to venue Wi-Fi, use that network and the saved venue address instead.')
venue=('Save the venue address','In Settings > WiFi, add the venue network. Use a 2.4 GHz network that allows devices to communicate. Join it on your phone, then open and bookmark the address shown by the meter.')
guides={
'PS-1':('Battery meter','A portable meter with a power switch and a button.',[
('Switch on','Slide the power switch on. If Wi-Fi is off, hold the button for three seconds. If Wi-Fi is already on, leave it on.'),join,openapp,venue,
('Change the reading','Hold the button for one second and release before three seconds to change modes. Double-click, then tap to change weighting. Selecting LEQ resets the running average and maximum.')],
'Software updates','Use Settings > Software. Keep power connected during an update. For USB repair, confirm the board size first. Older 4 MB units have a separate recovery procedure.'),
'PS-1W':('Install meter','A permanent USB-powered meter with a local display.',[
('Connect power','The unit starts when power is connected. Wi-Fi starts automatically. If you see a venue address, join that network and use the address directly.'),join,openapp,venue,
('Check your installation','Confirm that the live reading changes with the room. Set the venue limit and schedule in Settings. A screen saver can dim or blank the local display while measurements continue.')],
'If you lose the address','Check the saved bookmark or the venue router for the device. Ask your installer for help if access is locked. This model has no battery-meter button sequence.'),
'PS-1S':('Integrated LED meter','One PocketSPL with a built-in LED display.',[
('Connect power','Use the external USB-C power input. The display receives readings over the internal cable. You can use it offline without pairing a separate sign.'),join,openapp,
('Connect to venue Wi-Fi','Select Find my Wi-Fi, or open Settings > WiFi > Guided Wi-Fi setup. Choose the venue’s 2.4 GHz network, enter the password and tap Connect to Wi-Fi. Wait for confirmation.'),
('Bookmark your device','Save the address shown before switching your phone to venue Wi-Fi. Open that address and check the live reading. If setup did not finish, return to Guided Wi-Fi setup and retry.')],
'Updating your PS-1S','Use Settings > Software for approved releases. The USB service updater requires compatible firmware on both boards first. Ask your installer before using USB repair.'),
'PS-SIGN':('Standalone stage sign','A separate LED display paired with a meter over Wi-Fi.',[
('Start setup','Power on the sign. For an existing installation, hold WIFI SETUP for just over three seconds. Join the SPL-XXXXXX network shown on this sign.'),
('Connect to the venue','Open http://192.168.4.1 if setup does not open. Select the same 2.4 GHz venue network as the meter. For first-time code pairing, leave the meter ID blank. Choose Save and restart.'),
('Open the intended meter','Rejoin venue Wi-Fi on the same phone. Open the correct meter’s saved address. Go to Settings > Software > Stage signs. Unlock Settings if prompted.'),
('Match the code','Tap WIFI once on the intended sign. Match its serial number, enter all six digits on the phone and choose Pair screen within 90 seconds. Wait for PAIRED.'),
('Check the room','Confirm the sign follows this meter. For two rooms, pair one sign at a time. Use Remove sign on the original meter before moving a sign. The red level stays solid.')],
'If pairing fails','Start a new code after expiry or three incorrect attempts. Check both devices are on the same network and that the venue allows them to communicate.')}
for model,(title,sub,steps,help_title,help_body) in guides.items():
 c=Canvas(str(folder/(model+'.pdf')),pagesize=A4,invariant=True)
 c.setTitle('PocketSPL '+model+' | '+title)
 ink='#17263A'; accent='#12645D'; mute='#40536A'
 def text(x,y,t,size=12,col=ink,b=False):
  c.setFont('Helvetica-Bold' if b else 'Helvetica',size);c.setFillColor(HexColor(col));c.drawString(x,y,t)
 def para(x,y,t,w=430):
  for line in simpleSplit(t,'Helvetica',12,w):text(x,y,line,12,mute);y-=16
  return y
 text(42,788,'PocketSPL',19,ink,True);text(440,788,model,16,accent,True)
 c.setStrokeColor(HexColor('#C7D6D9'));c.line(42,770,553,770)
 text(42,720,title,31,ink,True);text(43,693,sub,13,mute)
 y=646
 for i,(t,d) in enumerate(steps):
  text(43,y,'0'+str(i+1),14,accent,True);text(88,y,t,15,ink,True)
  y=para(88,y-21,d,459)-23
 assert y>=175,(model,y)
 c.setFillColor(HexColor('#EAF4F2'));c.roundRect(40,73,515,114,11,fill=1,stroke=0)
 text(55,160,help_title,14,accent,True);assert para(55,139,help_body,390)>73
 url='https://overdrive-studios.github.io/pocketspl/#'+{'PS-1':'button','PS-1W':'install','PS-1S':'integrated','PS-SIGN':'sign'}[model]
 q=QrCodeWidget(url);box=q.getBounds();scale=86/(box[2]-box[0]);d=Drawing(86,86,transform=[scale,0,0,scale,0,0]);d.add(q)
 renderPDF.draw(d,c,458,99);c.linkURL(url,(458,86,544,185))
 text(473,88,'Online help',10,accent,True)
 text(43,43,'POCKETSPL    /    QUICK START',9,mute,True);text(427,43,'overdrive-studios',10,mute)
 c.save()
