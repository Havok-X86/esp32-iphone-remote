#import <Foundation/Foundation.h>
#import <CoreBluetooth/CoreBluetooth.h>
@interface Probe : NSObject <CBCentralManagerDelegate>
@property CBCentralManager *manager;
@property CBPeripheral *target;
@property BOOL connected;
@end
@implementation Probe
- (void)centralManagerDidUpdateState:(CBCentralManager *)central {
  printf("BT_STATE=%ld\n",(long)central.state);
  if(central.state==CBManagerStatePoweredOn)[central scanForPeripheralsWithServices:nil options:nil];
}
- (void)centralManager:(CBCentralManager *)central didDiscoverPeripheral:(CBPeripheral *)p advertisementData:(NSDictionary *)data RSSI:(NSNumber *)rssi {
  NSString *name=data[CBAdvertisementDataLocalNameKey]?:p.name;
  if(!self.target && [name isEqualToString:@"C6-iPhone-Pilot"]){
    self.target=p;[central stopScan];printf("SECOND_CONNECT_REQUEST\n");[central connectPeripheral:p options:nil];
  }
}
- (void)centralManager:(CBCentralManager *)central didConnectPeripheral:(CBPeripheral *)p {
  self.connected=YES;printf("SECOND_CONNECTED\n");
}
- (void)centralManager:(CBCentralManager *)central didFailToConnectPeripheral:(CBPeripheral *)p error:(NSError *)error {
  printf("SECOND_CONNECT_FAILED %s\n",error.description.UTF8String);
}
- (void)centralManager:(CBCentralManager *)central didDisconnectPeripheral:(CBPeripheral *)p error:(NSError *)error {
  self.connected=NO;printf("SECOND_DISCONNECTED\n");
}
@end
int main(){@autoreleasepool{setbuf(stdout,NULL);Probe *p=[Probe new];p.manager=[[CBCentralManager alloc]initWithDelegate:p queue:nil options:nil];[[NSRunLoop currentRunLoop]runUntilDate:[NSDate dateWithTimeIntervalSinceNow:16]];[p.manager stopScan];if(p.target)[p.manager cancelPeripheralConnection:p.target];[[NSRunLoop currentRunLoop]runUntilDate:[NSDate dateWithTimeIntervalSinceNow:1]];printf("PROBE_FINISHED\n");}}
