self.addEventListener('push',event=>{
  const {kind,id}=event.data?.json() || {};
  const body={opened:'Inés opened your envelope.',heart:'Inés liked your message.',
    drawing:'A handwritten reply is waiting for you.',test:'Notifications are on.'}[kind];
  event.waitUntil(self.registration.showNotification('Para Inés',{body:body || 'New activity',
    tag:kind+'-'+id,data:kind==='drawing' && /^[a-f0-9]{16}$/.test(id) ? '/?drawing='+id : '/?inbox=1'}));
});
self.addEventListener('notificationclick',event=>{
  event.notification.close();
  event.waitUntil(self.clients.openWindow(event.notification.data || '/'));
});
