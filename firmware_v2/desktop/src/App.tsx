import React from 'react';
import { Sidebar } from './components/Sidebar';
import { StatusBar } from './components/StatusBar';
import { TitleBar } from './components/TitleBar';
import { ConsoleTab } from './components/tabs/ConsoleTab';
import { DashboardTab } from './components/tabs/DashboardTab';
import { EffectsTab } from './components/tabs/EffectsTab';
import { PedalsTab } from './components/tabs/PedalsTab';
import { ProfilesTab } from './components/tabs/ProfilesTab';
import { SteeringTab } from './components/tabs/SteeringTab';
import { useWheelStore, WheelProvider } from './store/useWheelStore';

const WorkspaceShell: React.FC = () => {
  const { activeTab } = useWheelStore();

  return (
    <div className="flex h-screen w-screen flex-col overflow-hidden bg-bg text-slate-100">
      <TitleBar />
      <div className="flex min-h-0 flex-1">
        <Sidebar />
        <div className="flex min-w-0 flex-1 flex-col">
          <StatusBar />
          <main className="min-h-0 flex-1 overflow-y-auto p-4">
            {activeTab === 'dashboard' && <DashboardTab />}
            {activeTab === 'steering' && <SteeringTab />}
            {activeTab === 'effects' && <EffectsTab />}
            {activeTab === 'pedals' && <PedalsTab />}
            {activeTab === 'profiles' && <ProfilesTab />}
            {activeTab === 'console' && <ConsoleTab />}
          </main>
        </div>
      </div>
    </div>
  );
};

export const App: React.FC = () => {
  return (
    <WheelProvider>
      <WorkspaceShell />
    </WheelProvider>
  );
};

export default App;
